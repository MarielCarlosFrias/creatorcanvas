#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

#include "core/layers/Layer.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/mainwindow.h"
#include "ui/canvasview.h"
#include "ui/settingsdialog.h"
#include "ui/shortcutdialog.h"

using namespace cc;

namespace {
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

/// A janela de atalhos e de consulta: abre sem bloquear o editor.
class TestShortcutsWindow final : public QObject
{
    Q_OBJECT

private slots:
    void opensNonModal()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // Pela accao do menu (caminho real do utilizador).
        QAction* shortcuts = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action->text().contains(QStringLiteral("Atalhos"), Qt::CaseInsensitive)
                || action->text().contains(QStringLiteral("Shortcuts"), Qt::CaseInsensitive)) {
                shortcuts = action;
                break;
            }
        }
        if (shortcuts) {
            shortcuts->trigger();
            QCoreApplication::processEvents();
            auto* dlg = window.findChild<ShortcutDialog*>();
            QVERIFY(dlg);
            QVERIFY(!dlg->isModal());
            QVERIFY(dlg->isVisible());
        }
        window.close();
        QCoreApplication::processEvents();
    }

    void settingsAreReusedAndPreviewCanvasPreferences()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QAction* open = window.findChild<QAction*>(QStringLiteral("ActionSettings"));
        QVERIFY(open);
        open->trigger();
        QCoreApplication::processEvents();
        auto* dialog = window.findChild<SettingsDialog*>();
        QVERIFY(dialog);
        QVERIFY(dialog->isVisible());
        QVERIFY(!dialog->isModal());

        open->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(window.findChild<SettingsDialog*>(), dialog);
        QCOMPARE(window.findChildren<SettingsDialog*>().size(), 1);

        auto* showGrid = dialog->findChild<QCheckBox*>(QStringLiteral("SettingsShowGrid"));
        auto* snap = dialog->findChild<QCheckBox*>(QStringLiteral("SettingsSnapToGrid"));
        auto* apply = dialog->findChild<QPushButton*>(QStringLiteral("SettingsApplyButton"));
        auto* cancel = dialog->findChild<QPushButton*>(QStringLiteral("SettingsCancelButton"));
        auto* canvas = window.findChild<CanvasView*>();
        auto* gridAction = window.findChild<QAction*>(QStringLiteral("ActionToggleGrid"));
        auto* snapAction = window.findChild<QAction*>(QStringLiteral("ActionToggleSnap"));
        QVERIFY(showGrid && snap && apply && cancel && canvas && gridAction && snapAction);

        showGrid->setChecked(true);
        snap->setChecked(true);
        QTest::mouseClick(apply, Qt::LeftButton);
        QVERIFY(dialog->isVisible());
        QVERIFY(settings.showGridByDefault());
        QVERIFY(settings.snapToGridByDefault());
        QVERIFY(canvas->showGrid());
        QVERIFY(canvas->snapToGrid());
        QVERIFY(gridAction->isChecked());
        QVERIFY(snapAction->isChecked());

        // Uma edição posterior não aplicada não altera o canvas nem reabre.
        showGrid->setChecked(false);
        QTest::mouseClick(cancel, Qt::LeftButton);
        QTRY_VERIFY(!dialog->isVisible());
        QVERIFY(settings.showGridByDefault());
        QVERIFY(canvas->showGrid());
        QTRY_VERIFY(window.findChild<SettingsDialog*>() == nullptr);

        open->trigger();
        QCoreApplication::processEvents();
        dialog = window.findChild<SettingsDialog*>();
        QVERIFY(dialog);
        showGrid = dialog->findChild<QCheckBox*>(QStringLiteral("SettingsShowGrid"));
        QVERIFY(showGrid && showGrid->isChecked());
        dialog->close();
        QTRY_VERIFY(window.findChild<SettingsDialog*>() == nullptr);

        // O caminho inverso (menu → preferência/canvas) também fica gravado.
        gridAction->trigger();
        QVERIFY(!settings.showGridByDefault());
        QVERIFY(!canvas->showGrid());
        window.close();
        QCoreApplication::processEvents();
    }

    void settingsLanguageRetranslatesNumericTransformBar()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* transform = window.findChild<QWidget*>(
            QStringLiteral("NumericTransformBar"));
        auto* width = window.findChild<QDoubleSpinBox*>(
            QStringLiteral("TransformWidth"));
        QVERIFY(transform && width);
        auto* aspectLock = transform->findChild<QCheckBox*>();
        QVERIFY(aspectLock);
        QCOMPARE(width->accessibleName(), QStringLiteral("Width"));
        QCOMPARE(aspectLock->toolTip(), QStringLiteral("Keep aspect ratio"));

        QAction* open = window.findChild<QAction*>(QStringLiteral("ActionSettings"));
        QVERIFY(open);
        open->trigger();
        QCoreApplication::processEvents();
        auto* dialog = window.findChild<SettingsDialog*>();
        QVERIFY(dialog);
        auto* language = dialog->findChild<QComboBox*>(
            QStringLiteral("SettingsLanguage"));
        auto* apply = dialog->findChild<QPushButton*>(
            QStringLiteral("SettingsApplyButton"));
        QVERIFY(language && apply);
        language->setCurrentIndex(language->findData(QStringLiteral("pt-BR")));
        QTest::mouseClick(apply, Qt::LeftButton);

        QCOMPARE(i18n.currentLanguage(), QStringLiteral("pt-BR"));
        QVERIFY(dialog->isVisible());
        QCOMPARE(width->accessibleName(), QStringLiteral("Largura"));
        QCOMPARE(width->toolTip(), QStringLiteral("Largura"));
        QCOMPARE(aspectLock->toolTip(), QStringLiteral("Manter proporção"));
        dialog->close();
        window.close();
        QCoreApplication::processEvents();
    }

    void onboardingUsesTabsOnlyWhenSpaceIsLimited()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        MainWindow window(&settings, &i18n, nullptr, true);
        window.createDemoDocumentForSnapshot();
        window.resize(800, 520);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* layers = window.findChild<QDockWidget*>(QStringLiteral("LayersDock"));
        auto* onboarding = window.findChild<QDockWidget*>(QStringLiteral("OnboardingDock"));
        QVERIFY(layers && onboarding);
        // Tabificado, mas NÃO elevado sobre as Layers (critique F3):
        // o painel primário fica à frente; o onboarding é acessível pela tab.
        QTRY_VERIFY(window.tabifiedDockWidgets(layers).contains(onboarding));
        QVERIFY(layers->isVisible());
        // A tab corrente do grupo é a Layers (em offscreen, isVisible()
        // das duas docks tabificadas pode ser true ao mesmo tempo).
        {
            bool layersIsCurrentTab = false;
            for (QTabBar* bar : window.findChildren<QTabBar*>()) {
                const QStringList texts = [&bar] {
                    QStringList out;
                    for (int i = 0; i < bar->count(); ++i) out << bar->tabText(i);
                    return out;
                }();
                if (texts.contains(layers->windowTitle())
                    && texts.contains(onboarding->windowTitle())) {
                    layersIsCurrentTab =
                        bar->tabText(bar->currentIndex()) == layers->windowTitle();
                    break;
                }
            }
            QVERIFY(layersIsCurrentTab);
        }
        QVERIFY(!settings.onboardingDismissed());

        onboarding->raise();
        window.resize(1280, 800);
        QTRY_VERIFY(!window.tabifiedDockWidgets(layers).contains(onboarding));
        QVERIFY(onboarding->isVisible());
        QVERIFY(!settings.onboardingDismissed());

        window.resize(800, 520);
        QTRY_VERIFY(window.tabifiedDockWidgets(layers).contains(onboarding));
        QVERIFY(!settings.onboardingDismissed());
        window.close();
        QCoreApplication::processEvents();
    }

    void zoomStatusButtonOffersDirectPresetsAndFit()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* button = window.findChild<QToolButton*>(QStringLiteral("ZoomMenuButton"));
        auto* canvas = window.findChild<CanvasView*>();
        QVERIFY(button && canvas && button->menu());
        QCOMPARE(button->accessibleName(), QStringLiteral("Zoom options"));

        QAction* zoom200 = nullptr;
        for (QAction* action : button->menu()->actions())
            if (action->text() == QStringLiteral("200%"))
                zoom200 = action;
        QVERIFY(zoom200);
        zoom200->trigger();
        QTRY_COMPARE(canvas->zoom(), 2.0);
        QVERIFY(button->text().contains(QStringLiteral("200")));

        QVERIFY(!button->menu()->actions().isEmpty());
        button->menu()->actions().first()->trigger(); // existing Fit action
        QTRY_VERIFY(canvas->zoom() < 2.0);
        window.close();
        QCoreApplication::processEvents();
    }

    void trimCanvasToContentSupportsUndoAndRedo()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        Document* document = window.document();
        QVERIFY(document);
        const QSize originalSize(document->width(), document->height());
        const QList<LayerId> originalLayers = [document] {
            QList<LayerId> ids;
            for (const auto& layer : document->rootGroup()->children)
                ids.append(layer->id());
            return ids;
        }();
        for (const LayerId& id : originalLayers)
            QVERIFY(document->removeLayer(id));

        QImage pixels(2, 2, QImage::Format_ARGB32);
        pixels.fill(QColor(20, 120, 220, 255));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = document->assets().addImage(pixels);
        layer->naturalWidth = 2;
        layer->naturalHeight = 2;
        layer->transform.position = QPointF(5, 4);
        const LayerId layerId = layer->id();
        QVERIFY(document->addLayer(std::move(layer)));

        auto* trim = window.findChild<QAction*>(QStringLiteral("ActionTrimCanvas"));
        QVERIFY(trim);
        const auto actionWithShortcut = [&window](const QKeySequence& shortcut) {
            for (QAction* action : window.findChildren<QAction*>())
                if (action->shortcut() == shortcut)
                    return action;
            return static_cast<QAction*>(nullptr);
        };
        QAction* undo = actionWithShortcut(QKeySequence::Undo);
        QAction* redo = actionWithShortcut(QKeySequence::Redo);
        QVERIFY(undo && redo);

        trim->trigger();
        QCOMPARE(document->width(), 2);
        QCOMPARE(document->height(), 2);
        auto* trimmed = dynamic_cast<ImageLayer*>(document->findLayer(layerId));
        QVERIFY(trimmed);
        QCOMPARE(trimmed->transform.position, QPointF(1, 1));

        undo->trigger();
        QCOMPARE(QSize(document->width(), document->height()), originalSize);
        auto* restored = dynamic_cast<ImageLayer*>(document->findLayer(layerId));
        QVERIFY(restored);
        QCOMPARE(restored->transform.position, QPointF(5, 4));

        redo->trigger();
        QCOMPARE(QSize(document->width(), document->height()), QSize(2, 2));
        auto* redone = dynamic_cast<ImageLayer*>(document->findLayer(layerId));
        QVERIFY(redone);
        QCOMPARE(redone->transform.position, QPointF(1, 1));

        // Uma segunda execução já não tem margens para cortar e não pode
        // acrescentar um comando vazio por cima do trim no histórico.
        trim->trigger();
        undo->trigger();
        QCOMPARE(QSize(document->width(), document->height()), originalSize);
        auto* restoredAgain = dynamic_cast<ImageLayer*>(document->findLayer(layerId));
        QVERIFY(restoredAgain);
        QCOMPARE(restoredAgain->transform.position, QPointF(5, 4));
    }

    void quickExportShowsBusyProgressAndFinishesAsynchronously()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setLastExportDir(dir.path());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* quick = window.findChild<QAction*>(
            QStringLiteral("ActionQuickExportDocumentPng"));
        auto* progress = window.findChild<QProgressBar*>(
            QStringLiteral("ExportProgressBar"));
        auto* progressLabel = window.findChild<QLabel*>(
            QStringLiteral("ExportProgressLabel"));
        auto* quickLayer = window.findChild<QAction*>(
            QStringLiteral("ActionQuickExportLayerPng"));
        QVERIFY(quick && progress && progressLabel && quickLayer);
        QCOMPARE(progress->minimum(), 0);
        QCOMPARE(progress->maximum(), 0);
        QVERIFY(!progress->isVisible());
        QVERIFY(!progressLabel->isVisible());
        // Uma ação já desativada tem de continuar desativada no fim.
        quickLayer->setEnabled(false);

        const QString output = dir.filePath(QStringLiteral("document.png"));
        QVERIFY(!QFileInfo::exists(output));
        quick->trigger();
        // A conclusão é queued: ao regressar do trigger, o worker já pode
        // trabalhar e a UI continua a processar paint/events normalmente.
        QVERIFY(progress->isVisible());
        QVERIFY(progressLabel->isVisible());
        QVERIFY(!quick->isEnabled());
        QVERIFY(!quickLayer->isEnabled());
        QVERIFY(progressLabel->text().contains(
            QStringLiteral("Encoding"), Qt::CaseInsensitive));
        window.statusBar()->showMessage(QStringLiteral("Unrelated status"));
        QVERIFY(progressLabel->text().contains(
            QStringLiteral("Encoding"), Qt::CaseInsensitive));

        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(output), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!progress->isVisible(), 10000);
        QVERIFY(!progressLabel->isVisible());
        QVERIFY(quick->isEnabled());
        QVERIFY(!quickLayer->isEnabled());
        QVERIFY(settings.hasExported());
        QCOMPARE(settings.lastExportDir(), dir.path());
        QImage exported(output);
        QVERIFY(!exported.isNull());
        QVERIFY(exported.width() > 0 && exported.height() > 0);
        QVERIFY(window.statusBar()->currentMessage().contains(
            QStringLiteral("document.png"), Qt::CaseInsensitive));

        // Fechar durante uma segunda exportação não pode abandonar o worker:
        // o fecho é diferido e o ficheiro continua a ser gravado.
        QVERIFY(QFile::remove(output));
        quick->trigger();
        QVERIFY(progress->isVisible());
        window.close();
        QVERIFY(window.isVisible());
        QVERIFY(progressLabel->text().contains(
            QStringLiteral("closing"), Qt::CaseInsensitive));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(output), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 10000);
        QCoreApplication::processEvents();
    }

    void quickExportFailureReopensDestinationDialogAndRestoresActions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setLastExportDir(dir.path());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* quick = window.findChild<QAction*>(
            QStringLiteral("ActionQuickExportDocumentPng"));
        auto* progress = window.findChild<QProgressBar*>(
            QStringLiteral("ExportProgressBar"));
        QVERIFY(quick && progress && window.document());
        window.document()->setIccProfile(QByteArrayLiteral("not-an-icc-profile"));

        bool sawDestinationDialog = false;
        QString unexpectedWarning;
        QTimer modalTimer;
        connect(&modalTimer, &QTimer::timeout, &window, [&] {
            if (auto* dialog = qobject_cast<QFileDialog*>(
                    QApplication::activeModalWidget())) {
                sawDestinationDialog = true;
                dialog->reject();
            } else if (auto* box = qobject_cast<QMessageBox*>(
                           QApplication::activeModalWidget())) {
                unexpectedWarning = box->text();
                box->accept();
            }
        });
        modalTimer.start(10);

        const QString output = dir.filePath(QStringLiteral("document.png"));
        quick->trigger();
        QVERIFY(progress->isVisible());
        QVERIFY(!quick->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(sawDestinationDialog, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeModalWidget() == nullptr, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!progress->isVisible(), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(quick->isEnabled(), 10000);
        modalTimer.stop();

        QVERIFY2(unexpectedWarning.isEmpty(), qPrintable(unexpectedWarning));
        QVERIFY(!QFileInfo::exists(output));
        QVERIFY(!settings.hasExported());
        QVERIFY(window.isVisible());
        window.close();
        QCoreApplication::processEvents();
    }

    void failedExportCancelsDeferredCloseAndShowsTheError()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setLastExportDir(dir.path());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* quick = window.findChild<QAction*>(
            QStringLiteral("ActionQuickExportDocumentPng"));
        auto* progress = window.findChild<QProgressBar*>(
            QStringLiteral("ExportProgressBar"));
        QVERIFY(quick && progress && window.document());
        window.document()->setIccProfile(QByteArrayLiteral("not-an-icc-profile"));

        bool sawDestinationDialog = false;
        QString warningText;
        QTimer modalTimer;
        connect(&modalTimer, &QTimer::timeout, &window, [&] {
            if (auto* dialog = qobject_cast<QFileDialog*>(
                    QApplication::activeModalWidget())) {
                sawDestinationDialog = true;
                dialog->reject();
            } else if (auto* box = qobject_cast<QMessageBox*>(
                           QApplication::activeModalWidget())) {
                warningText = box->text();
                box->accept();
            }
        });
        modalTimer.start(10);

        const QString output = dir.filePath(QStringLiteral("document.png"));
        quick->trigger();
        QVERIFY(progress->isVisible());
        window.close();
        QVERIFY(window.isVisible());

        QTRY_VERIFY_WITH_TIMEOUT(!warningText.isEmpty(), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeModalWidget() == nullptr, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!progress->isVisible(), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(quick->isEnabled(), 10000);
        modalTimer.stop();

        QVERIFY(warningText.contains(QStringLiteral("profile"), Qt::CaseInsensitive));
        QVERIFY(!sawDestinationDialog);
        QVERIFY(!QFileInfo::exists(output));
        QVERIFY(!settings.hasExported());
        // Uma falha nunca fecha a janela nem esconde o erro atrás de outro diálogo.
        QVERIFY(window.isVisible());
        window.close();
        QCoreApplication::processEvents();
    }
};

QTEST_MAIN(TestShortcutsWindow)
#include "test_shortcuts_window.moc"
