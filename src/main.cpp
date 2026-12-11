#include "core/Document.h"
#include "core/image/BackgroundRemover.h"
#include "core/layers/Layer.h"
#include "core/serialization/ProjectFile.h"
#include "imageio/DocumentExporter.h"
#include "localization/i18nservice.h"
#include "services/logservice.h"
#include "services/settingsservice.h"
#include "ui/aibackgrounddialog.h"
#include "ui/darktheme.h"
#include "ui/mainwindow.h"
#include "ui/settingsdialog.h"
#include "ui/welcomedialog.h"
#include "ui/packbrowser.h"
#include "services/packstore.h"
#include "ui/themeicons.h"

#include <QApplication>
#include <QAction>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifndef APP_VERSION
#define APP_VERSION "0.0.0-dev"
#endif

// Builds com AddressSanitizer (preset linux-asan) correm LeakSanitizer no exit.
// Várias bibliotecas de sistema (fontconfig/pango/GTK3 via plugin libqgtk3 do
// Qt, e o onnxruntime) fazem alocações one-time no arranque que não libertam —
// falsos positivos ruidosos. Suprimimos esses vazamentos AQUI, embutidos no
// binário, para não precisarem de LSAN_OPTIONS; o LSan continua ativo para
// TODO o código do CreatorCanvas. Só compila com -fsanitize=address.
#if defined(__SANITIZE_ADDRESS__) || (defined(__has_feature) && __has_feature(address_sanitizer))
extern "C" const char* __lsan_default_suppressions()
{
    return "leak:libonnxruntime\n"
           "leak:FcValueSave\n"
           "leak:FcConfigSetDefaultSubstitute\n"
           "leak:libfontconfig\n"
           "leak:libpango\n"
           "leak:libpangocairo\n"
           "leak:libpangoft2\n"
           "leak:libharfbuzz\n"
           "leak:libgtk-3\n"
           "leak:libqgtk3\n";
}
#endif

int main(int argc, char *argv[])
{
    Q_INIT_RESOURCE(locales);

    QApplication app(argc, argv);

    // Must precede QSettings/QStandardPaths usage.
    QApplication::setOrganizationName(QStringLiteral("CreatorCanvas"));
    QApplication::setApplicationName(QStringLiteral("CreatorCanvas"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));

    app.setWindowIcon(cc::ThemeIcons::appIcon());

    // Limite explícito de alocação do decodificador: o default do Qt (256 MB)
    // só cobre ~64 MP e falhava com erro enganoso em imagens válidas até ao
    // nosso cap de 256 MP (ARGB32 ≈ 977 MB). Acima disto, os nossos próprios
    // checks (ImageLimits::isSupportedSize) rejeitam antes de alocar.
    QImageReader::setAllocationLimit(1100); // MB

    cc::SettingsService settings;
    cc::applyTheme(app, settings.darkModeEnabled());

    const QString dataDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    cc::LogService::init(dataDir + QStringLiteral("/logs"));
    qInfo() << "Starting CreatorCanvas" << QApplication::applicationVersion();

    cc::I18nService i18n(&settings);
    if (!i18n.loadAvailableLanguages())
        qWarning() << "Localization catalogs unavailable;"
                      " UI will fall back to raw keys.";

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("CreatorCanvas - Layer-based image editor for content creators"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption smokeTestOption(
        QStringLiteral("smoke-test"),
        QStringLiteral("Run quick startup smoke test headless and exit with 0 if healthy.")
    );
    parser.addOption(smokeTestOption);

    // Ferramenta de desenvolvimento: grava capturas da janela em vários
    // tamanhos para inspecionar o layout responsivo (não aparece na UI).
    QCommandLineOption uiSnapshotOption(
        QStringLiteral("ui-snapshot"),
        QStringLiteral("Capture the UI at several window sizes into <dir> (dev tool)."),
        QStringLiteral("dir"));
    parser.addOption(uiSnapshotOption);

    QCommandLineOption benchmarkOption(
        QStringLiteral("render-benchmark"),
        QStringLiteral("Render a synthetic 1920x1080/40-layer document a few times and print timings (dev tool).")
    );
    parser.addOption(benchmarkOption);

    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("Project file to open (.creatorcanvas)"), QStringLiteral("[file]"));

    parser.process(app);

    if (parser.isSet(smokeTestOption)) {
        qInfo() << "[SmokeTest] Starting full release self-check...";
        qInfo() << "[SmokeTest] Languages found:" << i18n.availableLanguages();
        if (i18n.availableLanguages().isEmpty()) {
            qCritical() << "[SmokeTest] FAIL: No language catalogs found!";
            return 1;
        }

        // 1. Model resolution and real inference check
        const QString model = cc::BackgroundRemover::findModelPath();
        qInfo() << "[SmokeTest] AI Model path:" << (!model.isEmpty() ? model : "none (optional)");
        if (!model.isEmpty() && cc::BackgroundRemover::isAvailable()) {
            qInfo() << "[SmokeTest] Running AI BackgroundRemover inference check...";
            cc::BackgroundRemover remover(model);
            if (remover.isLoaded()) {
                QImage testInput(64, 64, QImage::Format_ARGB32_Premultiplied);
                testInput.fill(Qt::red);
                QImage testOutput = remover.removeBackground(testInput);
                if (testOutput.isNull()) {
                    qCritical() << "[SmokeTest] FAIL: BackgroundRemover returned null image!";
                    return 2;
                }
                qInfo() << "[SmokeTest] BackgroundRemover inference OK (" << testOutput.width() << "x" << testOutput.height() << ")";
            }
        }

        // 2. Document creation, serialization and reload
        QTemporaryDir tmpDir;
        if (!tmpDir.isValid()) {
            qCritical() << "[SmokeTest] FAIL: Could not create temporary directory!";
            return 3;
        }

        cc::Document doc(1280, 720);
        auto textLayer = std::make_unique<cc::TextLayer>();
        textLayer->name = QStringLiteral("Smoke Text");
        textLayer->content = QStringLiteral("Hello Release Test");
        doc.addLayer(std::move(textLayer));

        const QString projPath = tmpDir.filePath(QStringLiteral("test_project.creatorcanvas"));
        QString saveError;
        QImage mockThumb(320, 180, QImage::Format_ARGB32);
        mockThumb.fill(Qt::blue);
        if (!cc::saveDocument(doc, projPath, &saveError, &mockThumb)) {
            qCritical() << "[SmokeTest] FAIL: saveDocument failed:" << saveError;
            return 4;
        }
        qInfo() << "[SmokeTest] Project save OK ->" << projPath;

        // Verify thumbnail extraction
        QImage extractedThumb = cc::loadProjectThumbnail(projPath);
        if (extractedThumb.isNull() || extractedThumb.width() != 320 || extractedThumb.height() != 180) {
            qCritical() << "[SmokeTest] FAIL: Thumbnail extraction failed or size mismatch!";
            return 5;
        }
        qInfo() << "[SmokeTest] Thumbnail check OK (" << extractedThumb.width() << "x" << extractedThumb.height() << ")";

        // Reload project
        QString loadError;
        auto reloaded = cc::loadDocument(projPath, &loadError);
        if (!reloaded || reloaded->rootGroup()->children.size() != 1) {
            qCritical() << "[SmokeTest] FAIL: loadDocument failed or layer count mismatch:" << loadError;
            return 6;
        }
        qInfo() << "[SmokeTest] Project reload OK (layers: " << reloaded->rootGroup()->children.size() << ")";

        // 3. Document export (PNG, JPEG, WebP)
        const QString exportPng = tmpDir.filePath(QStringLiteral("export.png"));
        const QString exportJpg = tmpDir.filePath(QStringLiteral("export.jpg"));
        const QString exportWebp = tmpDir.filePath(QStringLiteral("export.webp"));

        QString exportError;
        if (!cc::exportDocumentToImage(doc, exportPng, QStringLiteral("png"), 100, 1.0, &exportError)) {
            qCritical() << "[SmokeTest] FAIL: PNG export failed:" << exportError;
            return 7;
        }
        if (!cc::exportDocumentToImage(doc, exportJpg, QStringLiteral("jpeg"), 90, 1.0, &exportError)) {
            qCritical() << "[SmokeTest] FAIL: JPEG export failed:" << exportError;
            return 8;
        }

        const QByteArrayList supportedFormats = QImageWriter::supportedImageFormats();
        if (supportedFormats.contains("webp")) {
            if (!cc::exportDocumentToImage(doc, exportWebp, QStringLiteral("webp"), 90, 1.0, &exportError)) {
                qCritical() << "[SmokeTest] FAIL: WebP export failed:" << exportError;
                return 9;
            }
            qInfo() << "[SmokeTest] Exporters (PNG, JPEG, WebP) OK";
        } else if (qEnvironmentVariableIsSet("CC_REQUIRE_WEBP")) {
            qCritical() << "[SmokeTest] FAIL: CC_REQUIRE_WEBP=1 but WebP writer plugin is not present.";
            return 9;
        } else {
            qInfo() << "[SmokeTest] Exporters (PNG, JPEG) OK [WebP plugin not present in current Qt runtime]";
        }

        // 4. MainWindow headless instantiation and project opening
        cc::MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.openFromPath(projPath);
        qInfo() << "[SmokeTest] MainWindow initialized and project opened successfully.";

        qInfo() << "[SmokeTest] ALL CHECKS PASSED (100% HEALTHY).";
        cc::LogService::shutdown();
        return 0;
    }

    if (parser.isSet(benchmarkOption)) {
        cc::Document doc(1920, 1080);
        for (int i = 0; i < 40; ++i) {
            auto layer = std::make_unique<cc::TextLayer>();
            layer->name = QStringLiteral("Benchmark %1").arg(i);
            layer->content = QStringLiteral("CreatorCanvas render benchmark");
            layer->sizePt = 28 + (i % 7) * 4;
            layer->transform.position = QPointF(80 + (i % 8) * 220, 80 + (i / 8) * 180);
            doc.addLayer(std::move(layer));
        }
        constexpr int kRuns = 5;
        qInfo() << "[RenderBenchmark] 1920x1080, 40 text layers," << kRuns << "runs";
        for (int run = 0; run < kRuns; ++run) {
            QElapsedTimer timer;
            timer.start();
            QString error;
            const QImage image = cc::renderDocumentForExport(doc, 1.0, true, &error);
            const qint64 ms = timer.elapsed();
            if (image.isNull()) {
                qCritical() << "[RenderBenchmark] FAIL: render returned null:" << error;
                cc::LogService::shutdown();
                return 1;
            }
            qInfo() << "[RenderBenchmark] run" << run + 1 << "of" << kRuns
                    << image.width() << "x" << image.height() << "in" << ms << "ms";
        }
        cc::LogService::shutdown();
        return 0;
    }

    if (parser.isSet(uiSnapshotOption)) {
        const QString outDir = parser.value(uiSnapshotOption);
        QDir().mkpath(outDir);

        cc::MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        // Documento demo para o canvas não ficar vazio na captura.
        window.createDemoDocumentForSnapshot();
        window.show();

        const QList<QSize> sizes = {
            QSize(1600, 1000), QSize(1280, 800), QSize(1024, 700),
            QSize(900, 620), QSize(800, 520),
        };
        const QStringList tools = {
            QStringLiteral("select"), QStringLiteral("marquee"),
            QStringLiteral("crop"), QStringLiteral("scissors"),
            QStringLiteral("wand"), QStringLiteral("clone"),
            QStringLiteral("paint"), QStringLiteral("gradient"),
            QStringLiteral("flood"), QStringLiteral("retouch"),
            QStringLiteral("healing"), QStringLiteral("eyedropper"),
        };
        for (const QSize& size : sizes) {
            window.resize(size);
            for (const QString& tool : tools) {
                // Seleciona a ferramenta via menu Ferramentas (mesmo path
                // que o usuário usa), sem depender de atalhos.
                window.selectToolByName(tool);
                QApplication::processEvents();
                QApplication::processEvents();
                const QString path = QDir(outDir).filePath(
                    QStringLiteral("ui_%1x%2_%3.png")
                        .arg(size.width()).arg(size.height()).arg(tool));
                const QPixmap shot = window.grab();
                if (!shot.save(path))
                    qWarning() << "[UISnapshot] failed to save" << path;
                qInfo() << "[UISnapshot]" << path << shot.size();
            }
        }

        // Verificação da estrutura de menus: registra cada ação dos menus
        // críticos (Selecionar, Camada) para confirmar que os itens novos
        // (Modificar Seleção, Faixa de Cor, Fill/Adjustment) estão visíveis.
        for (QMenu* menu : window.menuBar()->findChildren<QMenu*>(
                 QString(), Qt::FindDirectChildrenOnly)) {
            for (QAction* act : menu->actions()) {
                if (act->text().isEmpty() || act->isSeparator())
                    continue;
                qInfo() << "[UISnapshot] menu"
                        << menu->title() << "->" << act->text()
                        << (act->menu() ? "(submenu)" : "");
                if (act->menu()) {
                    for (QAction* sub : act->menu()->actions()) {
                        if (!sub->text().isEmpty() && !sub->isSeparator())
                            qInfo() << "[UISnapshot]   sub"
                                    << menu->title() << ">"
                                    << act->text() << ">" << sub->text();
                    }
                }
            }
        }

        // Navegador de pacotes (fundos/texturas): a grelha tem de caber
        // no mínimo real do app.
        {
            cc::PackBrowser browser(&i18n);
            for (const QSize& size : {QSize(760, 560), QSize(620, 460)}) {
                browser.resize(size);
                QApplication::processEvents();
                QApplication::processEvents();
                const QString path = QDir(outDir).filePath(
                    QStringLiteral("pack_browser_%1x%2.png")
                        .arg(size.width()).arg(size.height()));
                const QPixmap shot = browser.grab();
                if (!shot.save(path))
                    qWarning() << "[UISnapshot] failed to save" << path;
                qInfo() << "[UISnapshot]" << path << shot.size();
            }
            browser.close();
        }

        // Ajustes não modais: o botão Aplicar/Repor e a nota de preview
        // precisam caber também no tamanho mínimo do diálogo.
        {
            cc::SettingsDialog dialog(&i18n, &settings);
            for (const QSize& size : {QSize(620, 500), QSize(480, 360)}) {
                dialog.resize(size);
                QApplication::processEvents();
                QApplication::processEvents();
                const QString path = QDir(outDir).filePath(
                    QStringLiteral("dialog_settings_%1x%2.png")
                        .arg(size.width()).arg(size.height()));
                const QPixmap shot = dialog.grab();
                if (!shot.save(path))
                    qWarning() << "[UISnapshot] failed to save" << path;
                qInfo() << "[UISnapshot]" << path << shot.size();
            }
            dialog.close();
        }

        // Diálogo de IA: precisa caber em 800x520 (mínimo real do app).
        {
            QImage demo(640, 360, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < demo.height(); ++y)
                for (int x = 0; x < demo.width(); ++x)
                    demo.setPixelColor(x, y, QColor(x * 255 / demo.width(),
                                                    y * 255 / demo.height(), 90));
            cc::AiBackgroundDialog dialog(demo, &i18n, nullptr, /*autoRunInference=*/false);
            for (const QSize& size : {QSize(800, 520), QSize(560, 380)}) {
                dialog.resize(size);
                QApplication::processEvents();
                QApplication::processEvents();
                const QString path = QDir(outDir).filePath(
                    QStringLiteral("dialog_ai_%1x%2.png")
                        .arg(size.width()).arg(size.height()));
                const QPixmap shot = dialog.grab();
                if (!shot.save(path))
                    qWarning() << "[UISnapshot] failed to save" << path;
                qInfo() << "[UISnapshot]" << path << shot.size();
            }
            dialog.close();
        }

        cc::LogService::shutdown();
        return 0;
    }

    // Primeira utilização: escolha de idioma antes de construir a UI.
    // Só no arranque normal — --smoke-test e --ui-snapshot passam sem ele.
    if (!settings.welcomeShown()) {
        cc::WelcomeDialog welcome(&i18n, &settings);
        welcome.exec();
    }

    cc::MainWindow window(&settings, &i18n);

    const QStringList positionalArgs = parser.positionalArguments();
    if (!positionalArgs.isEmpty()) {
        const QString projectPath = positionalArgs.first();
        if (QFile::exists(projectPath)) {
            window.openFromPath(projectPath);
        }
    }

    window.show();

    const int exitCode = QApplication::exec();
    qInfo() << "Exiting with code" << exitCode;
    cc::LogService::shutdown();
    return exitCode;
}
