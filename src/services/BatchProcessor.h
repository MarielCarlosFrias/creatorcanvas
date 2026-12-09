#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

namespace cc {

struct BatchImageOptions {
    QStringList operations;
    QSize resizeSize;
    /// true ajusta dentro das dimensões; false força largura/altura exatas.
    bool keepAspectRatio = true;
    /// Vazio preserva PNG/JPEG/WebP; outros formatos importados usam PNG.
    QByteArray outputFormat;
    int outputQuality = -1;
    bool overwrite = false;
    /// Polled before work and between independent operations; cannot interrupt
    /// inside Qt image scaling or an already-started atomic output commit.
    std::function<bool()> isCancelled;
};

/// Sufixo de saída coerente com o formato pedido ou com o conteúdo detetado.
/// Sem formato explícito preserva PNG/JPEG/WebP e o alias .jpg; os restantes
/// formatos usam PNG como fallback seguro.
QString batchOutputSuffix(const QString& inputPath,
                          const QByteArray& outputFormat = {});

/// Processa um ficheiro de imagem no batch, usando o mesmo importador robusto
/// da UI principal (incluindo PSD) e os exportadores PDF/SVG existentes.
/// |outputPath| pode omitir a extensão; ela é acrescentada a partir do formato.
bool processBatchImageFile(const QString& inputPath, const QString& outputPath,
                           const BatchImageOptions& options,
                           QString* errorMessage = nullptr);

} // namespace cc
