#include "exportcoordinator.h"

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "imageio/DocumentExporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QThread>

#include <exception>
#include <functional>

namespace cc {

ExportCoordinator::ExportCoordinator(QObject* parent)
    : QObject(parent)
{
}

QString ExportCoordinator::fileFilterForFormat(const QString& format)
{
    if (format == QLatin1String("jpeg"))
        return QStringLiteral("JPEG (*.jpg *.jpeg)");
    if (format == QLatin1String("webp"))
        return QStringLiteral("WebP (*.webp)");
    if (format == QLatin1String("pdf"))
        return QStringLiteral("PDF (*.pdf)");
    if (format == QLatin1String("svg"))
        return QStringLiteral("SVG (*.svg)");
    return QStringLiteral("PNG (*.png)");
}

QString ExportCoordinator::suffixForFormat(const QString& format)
{
    return QStringLiteral(".") + format.toLower();
}

QString ExportCoordinator::normalizedExportPath(const QString& path, const QString& format)
{
    QString result = path;
    const QString suffix = suffixForFormat(format);
    const bool hasJpegSuffix = format == QLatin1String("jpeg")
        && (result.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)
            || result.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive));
    if (!hasJpegSuffix && !result.endsWith(suffix, Qt::CaseInsensitive))
        result += suffix;
    return result;
}

QString ExportCoordinator::defaultExportName(const Document* document,
                                             const ExportSettings& settings)
{
    QString name = QStringLiteral("export");
    if (document && settings.exportSelectedLayerOnly
        && !settings.selectedLayerId.isNull()) {
        if (const Layer* layer = document->findLayer(settings.selectedLayerId)) {
            const QString trimmed = layer->name.trimmed();
            if (!trimmed.isEmpty())
                name = trimmed;
        }
    }
    return name;
}

QString ExportCoordinator::sanitizeFileStem(const QString& name, const QString& fallback)
{
    static const QRegularExpression invalidChars(
        QStringLiteral("[\\\\/:*?\"<>|\x00-\x1F]"));
    QString result = name;
    result.replace(invalidChars, QStringLiteral("_"));
    result = result.trimmed();
    while (!result.isEmpty() && (result.front() == QLatin1Char('.')
                                 || result.front() == QLatin1Char(' ')))
        result.remove(0, 1);
    while (!result.isEmpty() && (result.back() == QLatin1Char('.')
                                || result.back() == QLatin1Char(' ')))
        result.chop(1);
    return result.isEmpty() ? fallback : result;
}

QString ExportCoordinator::initialExportDir(const QString& lastExportDir,
                                           const QString& currentFilePath,
                                           const QString& suggestedDir)
{
    if (!suggestedDir.isEmpty())
        return suggestedDir;
    if (!lastExportDir.isEmpty() && QDir(lastExportDir).exists())
        return lastExportDir;
    if (!currentFilePath.isEmpty()) {
        const QString dir = QFileInfo(currentFilePath).absolutePath();
        if (QDir(dir).exists())
            return dir;
    }
    return QDir::homePath();
}

ExportSettings ExportCoordinator::quickPngSettings(bool selectedLayerOnly,
                                                   const QUuid& selectedLayerId)
{
    ExportSettings settings;
    settings.format = QStringLiteral("png");
    settings.quality = 95;
    settings.scale = 1.0;
    settings.transparent = true;
    settings.exportSelectedLayerOnly = selectedLayerOnly;
    settings.selectedLayerId = selectedLayerId;
    return settings;
}

bool ExportCoordinator::startWrite(
    const WritePayload& payload,
    const std::function<void(bool, const QString&, const QString&)>& onFinished)
{
    if (m_thread)
        return false;

    QPointer<ExportCoordinator> self(this);
    QThread* thread = QThread::create(
        [payload, onFinished, self]() {
            QString error;
            bool success = false;
            try {
                success = writeExportedImage(
                    payload.image, payload.path, payload.format, payload.quality,
                    payload.iccProfile, payload.colorSpace, &error);
            } catch (const std::exception& e) {
                success = false;
                error = QString::fromUtf8(e.what());
            } catch (...) {
                success = false;
                error = QStringLiteral("Unknown error while writing export.");
            }
            if (QCoreApplication* app = QCoreApplication::instance()) {
                QMetaObject::invokeMethod(app, [self, onFinished, path = payload.path,
                                               success, error]() {
                    // Se o coordinator foi destruído durante a escrita, o
                    // callback (que pode capturar o dono) não deve correr.
                    if (!self)
                        return;
                    if (onFinished) {
                        try {
                            onFinished(success, path, error);
                        } catch (...) {
                            qWarning() << "Export completion callback failed.";
                        }
                    }
                }, Qt::QueuedConnection);
            }
        });
    if (!thread)
        return false;

    m_thread = thread;
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_thread == thread)
            m_thread = nullptr;
    });
    thread->start();
    return true;
}

} // namespace cc
