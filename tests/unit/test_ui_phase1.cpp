#include <QtTest>
#include <QSignalSpy>
#include <QListWidget>
#include <QToolButton>
#include <QLabel>
#include <QPlainTextEdit>
#include <QMenu>
#include <QPainter>
#include <QImage>
#include <QActionGroup>
#include <QScrollArea>
#include <QScrollBar>

#include "ui/themeicons.h"
#include "ui/collapsiblesection.h"
#include "ui/startscreen.h"
#include "ui/newdocumentdialog.h"
#include <QSpinBox>
#include "ui/layerspanel.h"
#include "ui/historypanel.h"
#include "ui/textinspector.h"
#include "ui/darktheme.h"
#include "ui/toolslotbutton.h"
#include "core/history/CommandStack.h"
#include "core/history/DocumentCommands.h"
#include "localization/i18nservice.h"
#include "services/presetstore.h"
#include "services/recentfiles.h"
#include "services/settingsservice.h"
#include "core/Document.h"
#include "core/layers/Layer.h"
#include "core/templates/TemplateFactory.h"
#include "rendering/CanvasRenderer.h"

using namespace cc;

class TestUiPhase1 : public QObject
{
    Q_OBJECT

private slots:
    void testThemeIconsGeneration()
    {
        // Tools icons
        QVERIFY(!ThemeIcons::toolSelect().isNull());
        QVERIFY(!ThemeIcons::toolCrop().isNull());
        QVERIFY(!ThemeIcons::toolScissors().isNull());
        QVERIFY(!ThemeIcons::toolWand().isNull());
        QVERIFY(!ThemeIcons::toolClone().isNull());
        QVERIFY(!ThemeIcons::toolPaint().isNull());
        QVERIFY(!ThemeIcons::toolFlood().isNull());
        QVERIFY(!ThemeIcons::toolText().isNull());
        QVERIFY(!ThemeIcons::toolShape().isNull());

        // Layer controls icons
        QVERIFY(!ThemeIcons::layerVisibility(true).isNull());
        QVERIFY(!ThemeIcons::layerVisibility(false).isNull());
        QVERIFY(!ThemeIcons::layerLock(true).isNull());
        QVERIFY(!ThemeIcons::layerLock(false).isNull());
        QVERIFY(!ThemeIcons::layerTypeText().isNull());
        QVERIFY(!ThemeIcons::layerTypeImage().isNull());
        QVERIFY(!ThemeIcons::layerTypeShape().isNull());
        QVERIFY(!ThemeIcons::layerTypeGroup().isNull());
        QVERIFY(!ThemeIcons::layerTypeAdjustment().isNull());

        // Platform brand badges
        QVERIFY(!ThemeIcons::brandYoutube(32).isNull());
        QVERIFY(!ThemeIcons::brandInstagram(32).isNull());
        QVERIFY(!ThemeIcons::brandTiktok(32).isNull());
        QVERIFY(!ThemeIcons::brandBanner(32).isNull());
        QVERIFY(!ThemeIcons::emptyProjectsPlaceholder(64, 64).isNull());

        // App and action icons
        QVERIFY(!ThemeIcons::appIcon().isNull());
        QVERIFY(!ThemeIcons::actionSave().isNull());
        QVERIFY(!ThemeIcons::actionSaveAs().isNull());
        QVERIFY(!ThemeIcons::actionImport().isNull());
        QVERIFY(!ThemeIcons::actionExport().isNull());
        QVERIFY(!ThemeIcons::actionQuit().isNull());
        QVERIFY(!ThemeIcons::actionUndo().isNull());
        QVERIFY(!ThemeIcons::actionRedo().isNull());
        QVERIFY(!ThemeIcons::actionZoomIn().isNull());
        QVERIFY(!ThemeIcons::actionZoomOut().isNull());
        QVERIFY(!ThemeIcons::actionZoomFit().isNull());
        QVERIFY(!ThemeIcons::actionGrid().isNull());
        QVERIFY(!ThemeIcons::actionSnap().isNull());
        QVERIFY(!ThemeIcons::actionAlignLeft().isNull());
        QVERIFY(!ThemeIcons::actionAlignCenter().isNull());
        QVERIFY(!ThemeIcons::actionAlignRight().isNull());
        QVERIFY(!ThemeIcons::actionAlignTop().isNull());
        QVERIFY(!ThemeIcons::actionAlignMiddle().isNull());
        QVERIFY(!ThemeIcons::actionAlignBottom().isNull());
        QVERIFY(!ThemeIcons::actionDistributeH().isNull());
        QVERIFY(!ThemeIcons::actionDistributeV().isNull());
        QVERIFY(!ThemeIcons::actionSettings().isNull());
        QVERIFY(!ThemeIcons::actionAbout().isNull());
        QVERIFY(!ThemeIcons::actionCheck().isNull());
        QVERIFY(!ThemeIcons::actionCancel().isNull());
    }

    void testCollapsibleSection()
    {
        CollapsibleSection section(QStringLiteral("Settings"), true);
        QVERIFY(section.isExpanded());

        QSignalSpy spy(&section, &CollapsibleSection::toggled);
        section.setExpanded(false);
        QVERIFY(!section.isExpanded());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toBool(), false);

        section.setTitle(QStringLiteral("Nova Seção"));
        QCOMPARE(section.title(), QStringLiteral("Nova Seção"));
    }

    void testStartScreenRetranslate()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        PresetStore presets(tmpDir.path() + "/presets.json");
        RecentFiles recents(tmpDir.path() + "/recent.json");

        StartScreen screen(&i18n, &presets, &recents);

        // Switch to pt-BR and ensure no crashes and clean dynamic text
        QVERIFY(i18n.setLanguage(QStringLiteral("pt-BR")));
        QCOMPARE(i18n.currentLanguage(), QStringLiteral("pt-BR"));

        // Switch back to en
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        QCOMPARE(i18n.currentLanguage(), QStringLiteral("en"));
    }

    void testNewDocumentAspectLock()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        PresetStore presets(tmpDir.path() + "/presets.json");

        NewDocumentDialog dialog(&i18n, &presets);
        auto* lock = dialog.findChild<QToolButton*>(QStringLiteral("AspectLockButton"));
        QVERIFY(lock != nullptr);
        const auto spins = dialog.findChildren<QSpinBox*>();
        QVERIFY(spins.size() >= 2);
        QSpinBox* width = spins.at(0);
        QSpinBox* height = spins.at(1);
        width->setValue(200);
        height->setValue(100);
        lock->click(); // lock ratio 2:1
        QVERIFY(lock->isChecked());
        width->setValue(300);
        QCOMPARE(height->value(), 150);
        height->setValue(50);
        QCOMPARE(width->value(), 100);
        lock->click(); // unlock: independent again
        width->setValue(400);
        QCOMPARE(height->value(), 50);
    }

    void testLayersPanelThumbnailsAndRebuild()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        Document doc(800, 600, 96);

        // Add a Text layer
        auto text = std::make_unique<TextLayer>();
        text->content = QStringLiteral("Título Criativo");
        text->color = QColor(Qt::yellow);
        doc.addLayer(std::move(text));

        // Add a Shape layer
        auto shape = std::make_unique<ShapeLayer>();
        shape->fill = QColor(Qt::cyan);
        doc.addLayer(std::move(shape));

        LayersPanel panel(&i18n, nullptr);
        panel.setDocument(&doc);

        // Rebuild and refresh without crashing
        panel.refresh();
        QVERIFY(doc.rootGroup()->children.size() >= 2);
    }

    void testClipButtonTogglesClippingMask()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        CommandStack history;
        Document doc(800, 600, 96);

        // Base: camada de imagem (a base do recorte).
        auto base = std::make_unique<ImageLayer>();
        base->naturalWidth = 200;
        base->naturalHeight = 200;
        base->transform.position = QPointF(400, 300);
        const LayerId baseId = base->id();
        QVERIFY(doc.addLayer(std::move(base)));

        // Topo: a camada que será recortada.
        auto top = std::make_unique<ImageLayer>();
        top->naturalWidth = 200;
        top->naturalHeight = 200;
        top->transform.position = QPointF(400, 300);
        const LayerId topId = top->id();
        QVERIFY(doc.addLayer(std::move(top)));

        LayersPanel panel(&i18n, &history);
        panel.setDocument(&doc);
        panel.setSelectedLayer(topId);
        panel.refresh();

        // O botão de recorte existe e está habilitado.
        auto* clipBtn = panel.findChild<QToolButton*>(QStringLiteral("ClippedBtn"));
        QVERIFY(clipBtn != nullptr);
        QVERIFY(clipBtn->isEnabled());
        QVERIFY(!clipBtn->isChecked());

        // Clicar no botão recorta a camada (e o undo desfaz).
        QTest::mouseClick(clipBtn, Qt::LeftButton);
        QVERIFY2(doc.findLayer(topId)->clipped,
                 "o clique no botão Clip devia recortar a camada");
        QCOMPARE(history.undoCount(), 1);

        // Clicar de novo liberta.
        QTest::mouseClick(clipBtn, Qt::LeftButton);
        QVERIFY(!doc.findLayer(topId)->clipped);

        // Sem base visível abaixo, o recorte é recusado.
        doc.setLayerVisible(baseId, false);
        QTest::mouseClick(clipBtn, Qt::LeftButton);
        QVERIFY(!doc.findLayer(topId)->clipped);
    }

    void testClippingMaskWithTextBaseAndImportedImage()
    {
        // Cenário real: cria um TEXTO, depois importa uma IMAGEM por cima.
        // No Photoshop a camada de cima é recortada pela de baixo — a
        // imagem recortada pelo texto.
        Document doc(200, 100);

        auto text = std::make_unique<TextLayer>();
        text->content = QStringLiteral("CLIP");
        text->sizePt = 48;
        text->align = TextAlignment::Center;
        text->transform.position = QPointF(100, 50);
        QVERIFY(doc.addLayer(std::move(text)));

        QImage blue(200, 100, QImage::Format_ARGB32_Premultiplied);
        blue.fill(QColor(0, 120, 255));
        auto imported = std::make_unique<ImageLayer>();
        imported->name = QStringLiteral("imported.png");
        imported->assetId = doc.assets().addImage(blue);
        imported->naturalWidth = 200;
        imported->naturalHeight = 100;
        imported->transform.position = QPointF(100, 50);
        const LayerId imageId = imported->id();
        QVERIFY(doc.addLayer(std::move(imported)));

        // A imagem (topo) é recortada pelo texto (base).
        QVERIFY(doc.setLayerClipped(imageId, true));

        QImage out(200, 100, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        {
            QPainter p(&out);
            RenderOptions options;
            options.drawCheckerboard = false;
            renderDocument(doc, &p, QTransform(), options);
        }

        int bluePixels = 0;
        int transparentPixels = 0;
        for (int y = 0; y < out.height(); ++y) {
            for (int x = 0; x < out.width(); ++x) {
                const QRgb c = qUnpremultiply(out.pixel(x, y));
                if (qAlpha(c) == 0)
                    ++transparentPixels;
                else if (qBlue(c) > 150)
                    ++bluePixels;
            }
        }
        QVERIFY2(bluePixels > 100,
                 qPrintable(QStringLiteral("a imagem recortada devia mostrar "
                                           "azul sobre as letras (%1 px)")
                                .arg(bluePixels)));
        QVERIFY2(transparentPixels > 100,
                 qPrintable(QStringLiteral("fora das letras devia ficar "
                                           "transparente (%1 px)")
                                .arg(transparentPixels)));
    }

    void testClippingMaskIgnoresOpaqueLayersBelowBase()
    {
        // Regressão: a máscara de recorte usa o alfa da camada BASE
        // (imediatamente abaixo da recortada), NÃO o alfa de todo o
        // acumulado. Com um BackgroundLayer opaco por baixo, o recorte
        // tem de continuar a usar só o texto.
        Document doc(200, 100);

        auto bg = std::make_unique<BackgroundLayer>();
        bg->fill = QColor(0x1a, 0x1d, 0x24);
        QVERIFY(doc.addLayer(std::move(bg)));

        auto text = std::make_unique<TextLayer>();
        text->content = QStringLiteral("CLIP");
        text->sizePt = 48;
        text->align = TextAlignment::Center;
        text->transform.position = QPointF(100, 50);
        QVERIFY(doc.addLayer(std::move(text)));

        QImage blue(200, 100, QImage::Format_ARGB32_Premultiplied);
        blue.fill(QColor(0, 120, 255));
        auto imported = std::make_unique<ImageLayer>();
        imported->assetId = doc.assets().addImage(blue);
        imported->naturalWidth = 200;
        imported->naturalHeight = 100;
        imported->transform.position = QPointF(100, 50);
        const LayerId imageId = imported->id();
        QVERIFY(doc.addLayer(std::move(imported)));

        QVERIFY(doc.setLayerClipped(imageId, true));

        QImage out(200, 100, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        {
            QPainter p(&out);
            RenderOptions options;
            options.drawCheckerboard = false;
            renderDocument(doc, &p, QTransform(), options);
        }

        // O azul (recortado) só pode aparecer sobre as letras.
        int bluePixels = 0;
        for (int y = 0; y < out.height(); ++y) {
            for (int x = 0; x < out.width(); ++x) {
                const QRgb c = qUnpremultiply(out.pixel(x, y));
                if (qAlpha(c) > 0 && qBlue(c) > 150 && qRed(c) < 100)
                    ++bluePixels;
            }
        }
        QVERIFY2(bluePixels > 100 && bluePixels < 6000,
                 qPrintable(QStringLiteral(
                     "o recorte devia mostrar azul SÓ sobre as letras "
                     "(%1 px — se cobre quase tudo, a base errada foi usada)")
                                .arg(bluePixels)));
    }

    void testTemplatesCreationAndLayerLoading()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        const auto templates = TemplateFactory::availableTemplates();
        QCOMPARE(templates.size(), 16);

        for (const auto& tmpl : templates) {
            auto doc = TemplateFactory::createTemplate(tmpl.kind, &i18n);
            QVERIFY(doc != nullptr);
            QCOMPARE(doc->width(), tmpl.width);
            QCOMPARE(doc->height(), tmpl.height);
            QVERIFY(doc->rootGroup()->children.size() >= 3);

            LayersPanel panel(&i18n, nullptr);
            panel.setDocument(doc.get());
            panel.refresh();
        }
    }

    void testCreativeShapesAndKinds()
    {
        Document doc(1280, 720, 96);
        auto shape = std::make_unique<ShapeLayer>();
        shape->kind = ShapeKind::Rectangle;
        const LayerId id = shape->id();
        doc.addLayer(std::move(shape));

        // Test mutating shape kind to SpeechBubble
        QVERIFY(doc.setShapeKind(id, ShapeKind::SpeechBubble));
        auto* layer = static_cast<ShapeLayer*>(doc.findLayer(id));
        QVERIFY(layer != nullptr);
        QCOMPARE(layer->kind, ShapeKind::SpeechBubble);

        // Test mutating shape kind to Heart
        QVERIFY(doc.setShapeKind(id, ShapeKind::Heart));
        QCOMPARE(layer->kind, ShapeKind::Heart);

        // Test undo/redo with SetShapeKindCommand
        CommandStack history;
        history.execute(std::make_unique<SetShapeKindCommand>(
            doc, id, QStringLiteral("shape.kind"), &Document::setShapeKind,
            ShapeKind::Heart, ShapeKind::Star));
        QCOMPARE(layer->kind, ShapeKind::Star);

        history.undo();
        QCOMPARE(layer->kind, ShapeKind::Heart);

        history.redo();
        QCOMPARE(layer->kind, ShapeKind::Star);
    }

    void testThemeSwitching()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        CommandStack history;
        Document doc(800, 600, 96);

        LayersPanel layersPanel(&i18n, &history);
        layersPanel.setDocument(&doc);

        HistoryPanel historyPanel(&i18n, &history);
        CollapsibleSection section(QStringLiteral("Effects"), true);

        // Switch to Light Mode
        applyTheme(*qApp, false);
        const QColor lightWindow = qApp->palette().color(QPalette::Window);
        QVERIFY(lightWindow.value() >= 128);

        layersPanel.refresh();
        historyPanel.refresh();

        // Switch to Dark Mode
        applyTheme(*qApp, true);
        const QColor darkWindow = qApp->palette().color(QPalette::Window);
        QVERIFY(darkWindow.value() < 128);

        layersPanel.refresh();
        historyPanel.refresh();
    }

    void testHistoryPanelIntegration()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        CommandStack history;
        Document doc(800, 600, 96);

        HistoryPanel panel(&i18n, &history);
        auto* list = panel.findChild<QListWidget*>(QStringLiteral("HistoryListWidget"));
        auto* undoBtn = panel.findChild<QToolButton*>(QStringLiteral("HistoryUndoButton"));
        auto* redoBtn = panel.findChild<QToolButton*>(QStringLiteral("HistoryRedoButton"));
        auto* statusLabel = panel.findChild<QLabel*>(QStringLiteral("HistoryStatusLabel"));

        QVERIFY(list != nullptr);
        QVERIFY(undoBtn != nullptr);
        QVERIFY(redoBtn != nullptr);
        QVERIFY(statusLabel != nullptr);

        // Initial state: Item 0 is New Document
        QCOMPARE(list->count(), 1);
        QCOMPARE(history.currentIndex(), 0);
        QCOMPARE(undoBtn->isEnabled(), false);
        QCOMPARE(redoBtn->isEnabled(), false);
        QCOMPARE(statusLabel->text(), QStringLiteral("0 / 0"));

        // Execute command 1 (Add Shape Layer)
        history.execute(std::make_unique<AddLayerCommand>(doc, std::make_unique<ShapeLayer>()));
        QCOMPARE(list->count(), 2);
        QCOMPARE(history.currentIndex(), 1);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), false);
        QCOMPARE(statusLabel->text(), QStringLiteral("1 / 1"));

        // Execute command 2 (Add Text Layer)
        history.execute(std::make_unique<AddLayerCommand>(doc, std::make_unique<TextLayer>()));
        QCOMPARE(list->count(), 3);
        QCOMPARE(history.currentIndex(), 2);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), false);
        QCOMPARE(statusLabel->text(), QStringLiteral("2 / 2"));

        // Click past item (Item 1: Shape layer) -> should rewind 1 step
        emit list->itemClicked(list->item(1));
        QCOMPARE(history.currentIndex(), 1);
        QCOMPARE(list->currentRow(), 1);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), true);
        QCOMPARE(statusLabel->text(), QStringLiteral("1 / 2"));

        // Click state 0 (Initial document) -> should rewind to 0
        emit list->itemClicked(list->item(0));
        QCOMPARE(history.currentIndex(), 0);
        QCOMPARE(list->currentRow(), 0);
        QCOMPARE(undoBtn->isEnabled(), false);
        QCOMPARE(redoBtn->isEnabled(), true);
        QCOMPARE(statusLabel->text(), QStringLiteral("0 / 2"));

        // Click redo button
        redoBtn->click();
        QCOMPARE(history.currentIndex(), 1);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), true);

        // Click redo button again to reach head
        redoBtn->click();
        QCOMPARE(history.currentIndex(), 2);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), false);

        // Click undo button
        undoBtn->click();
        QCOMPARE(history.currentIndex(), 1);
        QCOMPARE(undoBtn->isEnabled(), true);
        QCOMPARE(redoBtn->isEnabled(), true);
    }

    void testTextInspectorDebounce()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        CommandStack history;
        Document doc(800, 600, 96);

        auto textLayer = std::make_unique<TextLayer>();
        textLayer->content = QStringLiteral("Primeiro Texto");
        const LayerId textId = textLayer->id();
        doc.addLayer(std::move(textLayer));

        TextInspector inspector(&i18n, &doc, &history);
        inspector.setSelectedLayer(textId);

        auto* edit = inspector.findChild<QPlainTextEdit*>();
        QVERIFY(edit != nullptr);
        QCOMPARE(edit->toPlainText(), QStringLiteral("Primeiro Texto"));

        // Simulate typing into the plain text editor
        edit->setPlainText(QStringLiteral("Texto Atualizado"));

        // Live visual feedback: Document was updated immediately
        auto* layer = static_cast<TextLayer*>(doc.findLayer(textId));
        QVERIFY(layer != nullptr);
        QCOMPARE(layer->content, QStringLiteral("Texto Atualizado"));

        // Debounce: History has NOT recorded a command per-keystroke yet
        QCOMPARE(history.totalCount(), 0);

        // Explicitly commit (as happens when debounce timer triggers or widget loses focus)
        inspector.commitPendingTextChange();
        QCOMPARE(history.totalCount(), 1);
        QCOMPARE(history.commandNameAt(0), QStringLiteral("layer.text"));

        // Undo properly restores original text before typing started
        history.undo();
        QCOMPARE(layer->content, QStringLiteral("Primeiro Texto"));

        // Redo properly restores final typed text
        history.redo();
        QCOMPARE(layer->content, QStringLiteral("Texto Atualizado"));
    }

    void testTextInspectorSizeHintPreventsClipping()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("sv")));

        const QFont originalFont = QApplication::font();
        QFont largeFont = originalFont;
        largeFont.setPointSize(originalFont.pointSize() + 4);
        QApplication::setFont(largeFont);
        struct FontRestorer {
            QFont font;
            ~FontRestorer() { QApplication::setFont(font); }
        } fontRestorer{originalFont};

        Document doc(800, 600, 96);
        auto textLayer = std::make_unique<TextLayer>();
        const LayerId textId = textLayer->id();
        QVERIFY(doc.addLayer(std::move(textLayer)));
        TextInspector inspector(&i18n, &doc, nullptr);
        // Sem camada de texto o inspector mostra o estado vazio (conteúdo
        // oculto); a garantia de não-cortar aplica-se com conteúdo visível.
        inspector.setSelectedLayer(textId);
        for (auto* section : inspector.findChildren<CollapsibleSection*>())
            section->setExpanded(true);

        auto* scroll = inspector.findChild<QScrollArea*>();
        QVERIFY(scroll != nullptr);
        inspector.show();
        QVERIFY(QTest::qWaitForWindowExposed(&inspector));
        inspector.resize(inspector.minimumSizeHint().width(), 700);
        QTest::qWait(20);

        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    }

    void testLayersPanelAdjustmentMenu()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        CommandStack history;
        Document doc(800, 600, 96);
        LayersPanel panel(&i18n, &history);
        panel.setDocument(&doc);

        bool received = false;
        cc::AdjustmentType receivedType = cc::AdjustmentType::Levels;
        QObject::connect(&panel, &LayersPanel::addAdjustmentRequested,
                         [&](cc::AdjustmentType type) {
            received = true;
            receivedType = type;
        });

        const auto buttons = panel.findChildren<QToolButton*>();
        QToolButton* adjustBtn = nullptr;
        for (auto* btn : buttons) {
            if (btn->menu() && btn->toolTip().contains(QStringLiteral("Adjustment"), Qt::CaseInsensitive)) {
                adjustBtn = btn;
                break;
            }
        }
        QVERIFY(adjustBtn != nullptr);
        QVERIFY(adjustBtn->menu() != nullptr);
        const auto actions = adjustBtn->menu()->actions();
        QVERIFY(!actions.isEmpty());

        actions.first()->trigger();
        QVERIFY(received);
        QCOMPARE(receivedType, cc::AdjustmentType::BrightnessContrast);
    }

    void testToolSlotButton()
    {
        // 1. Criação de ações para um slot (ex: Seleção de Pixels: Marquee, Scissors, Wand)
        auto* act1 = new QAction(QStringLiteral("Marquee Tool"), this);
        act1->setCheckable(true);
        act1->setIcon(ThemeIcons::toolMarquee());

        auto* act2 = new QAction(QStringLiteral("Lasso Tool"), this);
        act2->setCheckable(true);
        act2->setShortcut(QKeySequence(QStringLiteral("Q")));
        act2->setIcon(ThemeIcons::toolScissors());

        auto* act3 = new QAction(QStringLiteral("Magic Wand Tool"), this);
        act3->setCheckable(true);
        act3->setIcon(ThemeIcons::toolWand());

        auto* group = new QActionGroup(this);
        group->addAction(act1);
        group->addAction(act2);
        group->addAction(act3);
        act1->setChecked(true);

        // 2. Inicializa o ToolSlotButton com as 3 ações
        ToolSlotButton slotBtn({act1, act2, act3});
        QCOMPARE(slotBtn.toolActions().size(), 3);
        QCOMPARE(slotBtn.currentAction(), act1);
        QCOMPARE(slotBtn.popupMode(), QToolButton::DelayedPopup);
        QVERIFY(slotBtn.menu() != nullptr);
        QCOMPARE(slotBtn.menu()->actions().size(), 3);

        // 3. Simula seleção de outra ferramenta via atalho / toggled
        act2->setChecked(true);
        QCOMPARE(slotBtn.currentAction(), act2);
        QCOMPARE(slotBtn.text(), QStringLiteral("Lasso Tool"));

        // 4. Simula seleção via menu / triggered
        act3->trigger();
        QCOMPARE(slotBtn.currentAction(), act3);
        QCOMPARE(slotBtn.text(), QStringLiteral("Magic Wand Tool"));

        // 4b. Tooltip do grupo lista as ferramentas irmãs com atalhos vivos
        // (flyout descoberto só pelo triângulo de 5px era invisível).
        {
            const QString tip = slotBtn.toolTip();
            QVERIFY2(tip.contains(QStringLiteral("Marquee Tool")), qPrintable(tip));
            QVERIFY2(tip.contains(QStringLiteral("Lasso Tool")), qPrintable(tip));
            QVERIFY(tip.contains(QKeySequence(QStringLiteral("Q")).toString(QKeySequence::NativeText)));
        }

        // 5. Verifica slot com ferramenta única (sem menu nem popup)
        auto* singleAct = new QAction(QStringLiteral("Move Tool"), this);
        ToolSlotButton singleBtn({singleAct});
        QCOMPARE(singleBtn.toolActions().size(), 1);
        QCOMPARE(singleBtn.currentAction(), singleAct);
        QVERIFY(singleBtn.menu() == nullptr);
    }

};

QTEST_MAIN(TestUiPhase1)
#include "test_ui_phase1.moc"
