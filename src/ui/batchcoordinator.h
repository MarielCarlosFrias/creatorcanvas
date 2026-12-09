#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

namespace cc {

class I18nService;

/// Entrada imutável de um job de batch, separada do diálogo e do MainWindow.
struct BatchJob {
    QStringList files;
    QString outputDir;
    QStringList operations;
    QSize resizeSize;
    bool keepAspectRatio = true;
    QByteArray outputFormat;
    int outputQuality = -1;
    bool overwrite = false;
};

struct BatchRunSummary {
    int processed = 0;
    int succeeded = 0;
    bool canceled = false;
    QStringList errors;
};

/// Orquestra um job de batch sem conhecer widgets: produz o caminho de saída,
/// chama o processador por ficheiro e agrega erros. O callback de progresso
/// devolve false para cancelar e roda sempre na thread da UI.
class BatchCoordinator final
{
public:
    static QString outputPathFor(const BatchJob& job, const QString& inputPath);
    /// Devolve mensagem vazia quando o job é executável; caso contrário explica o motivo.
    static QString validateJob(const BatchJob& job);
    static bool processFile(const QString& inputPath, const QString& outputPath,
                            const QStringList& operations, const QSize& resizeSize,
                            bool keepAspectRatio, const QByteArray& outputFormat,
                            int outputQuality, bool overwrite,
                            QString* errorMessage = nullptr,
                            const std::function<bool()>& isCancelled = {});
    static BatchRunSummary run(const BatchJob& job,
                               I18nService* i18n,
                               const std::function<bool(int processed, const QString& currentFile)>& progress);
};

} // namespace cc
