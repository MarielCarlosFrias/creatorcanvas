#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QString>

#include "core/color/ColorSpace.h"
#include "ui/exportdialog.h"


namespace cc {

class Document;
class I18nService;

/// Pequeno orquestrador de decisões e escrita assíncrona de exportações raster.
/// Mantém o MainWindow como composition root da UI, mas tira-lhe as regras
/// de nome/filtro/sufixo e o ciclo de vida do QThread de escrita.
class ExportCoordinator final : public QObject
{
    Q_OBJECT
public:
    explicit ExportCoordinator(QObject* parent = nullptr);

    static QString fileFilterForFormat(const QString& format);
    static QString suffixForFormat(const QString& format);
    /// Acrescenta o sufixo esperado quando o caminho não o tem (jpeg aceita .jpg/.jpeg).
    static QString normalizedExportPath(const QString& path, const QString& format);
    static QString defaultExportName(const Document* document, const ExportSettings& settings);
    /// Nome de ficheiro seguro para diálogos de exportación/quick export;
    /// devolve |fallback| quando o nome fica vazio depois da sanitização.
    static QString sanitizeFileStem(const QString& name, const QString& fallback = QStringLiteral("export"));
    /// Pasta inicial de exportação: sugerida → última usada válida → pasta do projeto → home.
    static QString initialExportDir(const QString& lastExportDir,
                                    const QString& currentFilePath,
                                    const QString& suggestedDir = QString());
    /// Settings padrão das quick exports PNG (documento ou camada).
    static ExportSettings quickPngSettings(bool selectedLayerOnly = false,
                                           const QUuid& selectedLayerId = {});

    /// Dados copiados que o worker pode usar sem tocar no Document/UI.
    struct WritePayload {
        QImage image;
        QString path;
        QString format;
        int quality = 95;
        QByteArray iccProfile;
        ColorSpace colorSpace = ColorSpace::sRGB;
    };

    /// Inicia a codificação/escrita numa thread própria. O callback roda na thread da UI.
    /// Devolve false se já houver uma escrita em curso.
    bool startWrite(const WritePayload& payload,
                    const std::function<void(bool, const QString&, const QString&)>& onFinished);

    bool isRunning() const { return m_thread != nullptr; }

private:
    QPointer<QThread> m_thread;
};

} // namespace cc
