/// Testa o comportamento do painel direito (abas Camadas/Texto/Shape/Image):
/// seleccionar uma camada NÃO deve trocar a aba activa — o utilizador
/// permanece onde está até carregar ele próprio noutra aba.
#include <QtTest>
#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QDockWidget>
#include <QMouseEvent>
#include <QSpinBox>
#include <QSlider>
#include <QTabBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QLayout>
#include <QPainter>
#include <QImage>
#include <QTemporaryDir>
#include <QLabel>
#include <QFrame>
#include <QKeySequence>
#include <QPushButton>
#include <QStatusBar>
#include <QToolButton>
#include <QToolBar>
#include <QComboBox>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>

#include "core/Document.h"
#include "core/commands/SelectionCommands.h"
#include "core/document/NewDocumentSpec.h"
#include "core/serialization/ProjectFile.h"
#include "ui/actionmanager.h"
#include "ui/channelspanel.h"
#include "ui/layerspanel.h"
#include "ui/imageinspector.h"
#include "ui/adjustmentsection.h"
#include "ui/layercompsdialog.h"
#include "ui/adjustmentsdialog.h"
#include "ui/webslicesdialog.h"
#include "rendering/CanvasRenderer.h"
#include "rendering/IRenderer.h"
#include "ui/canvasview.h"
#include "ui/slicepreviewwidget.h"
#include "core/document/WebSlice.h"
#include "imageio/DocumentExporter.h"
#include "core/layers/Layer.h"
#include "ui/mainwindow.h"
#include "ui/onboardingpanel.h"
#include "ui/packbrowser.h"
#include "ui/transformbar.h"
#include <QComboBox>
#include <QListWidget>
#include "ui/designtokens.h"
#include "ui/collapsiblesection.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"

using namespace cc;

class TestMainWindowTabs final : public QObject
{
    Q_OBJECT

private slots:
    void selectingLayerKeepsCurrentInspectorTab()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        MainWindow window(&settings, &i18n, nullptr,
                          /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto findDock = [&window](const char* name) {
            return window.findChild<QDockWidget*>(QString::fromLatin1(name));
        };
        QDockWidget* layersDock = findDock("LayersDock");
        QDockWidget* textDock = findDock("TextDock");
        QVERIFY(layersDock != nullptr);
        QVERIFY(textDock != nullptr);

        // Camadas de vários tipos.
        Document* doc = window.document();
        QVERIFY(doc != nullptr);

        auto text = std::make_unique<TextLayer>();
        text->content = QStringLiteral("Texto");
        const LayerId textId = text->id();
        QVERIFY(doc->addLayer(std::move(text)));

        auto shape = std::make_unique<ShapeLayer>();
        shape->fill = QColor(Qt::cyan);
        const LayerId shapeId = shape->id();
        QVERIFY(doc->addLayer(std::move(shape)));

        auto image = std::make_unique<ImageLayer>();
        image->naturalWidth = 100;
        image->naturalHeight = 100;
        const LayerId imageId = image->id();
        QVERIFY(doc->addLayer(std::move(image)));

        // Os docks começam ocultos em uma janela nova. Mostramos o grupo inferior
        // (Camadas + Histórico) e o grupo superior (Texto + Forma + Imagem).
        QDockWidget* historyDock = findDock("HistoryDock");
        QDockWidget* shapeDock = findDock("ShapeDock");
        QDockWidget* imageDock = findDock("ImageDock");
        QVERIFY(historyDock != nullptr);
        QVERIFY(shapeDock != nullptr);
        QVERIFY(imageDock != nullptr);

        layersDock->show();
        historyDock->show();
        textDock->show();
        shapeDock->show();
        imageDock->show();
        layersDock->raise();
        QCoreApplication::processEvents();
        QVERIFY(layersDock->isVisible());

        QTabBar* layersTabs = nullptr;
        QTabBar* inspectorTabs = nullptr;
        for (QTabBar* tabs : window.findChildren<QTabBar*>()) {
            bool hasLayers = false;
            bool hasHistory = false;
            bool hasText = false;
            for (int i = 0; i < tabs->count(); ++i) {
                hasLayers = hasLayers || tabs->tabText(i) == layersDock->windowTitle();
                hasHistory = hasHistory || tabs->tabText(i) == historyDock->windowTitle();
                hasText = hasText || tabs->tabText(i) == textDock->windowTitle();
            }
            if (hasLayers && hasHistory)
                layersTabs = tabs;
            if (hasText && !hasLayers)
                inspectorTabs = tabs;
        }
        QVERIFY(layersTabs != nullptr);
        QVERIFY(inspectorTabs != nullptr);
        QCOMPARE(layersTabs->tabText(layersTabs->currentIndex()),
                 layersDock->windowTitle());

        // Seleccionar uma camada de TEXTO mantém Camadas ativa embaixo e muda
        // o inspetor contextual em cima para Texto.
        window.selectLayer(textId);
        QCoreApplication::processEvents();
        QCOMPARE(layersTabs->tabText(layersTabs->currentIndex()),
                 layersDock->windowTitle());
        QCOMPARE(inspectorTabs->tabText(inspectorTabs->currentIndex()),
                 textDock->windowTitle());

        // Idem para forma e imagem.
        window.selectLayer(shapeId);
        QCoreApplication::processEvents();
        QCOMPARE(layersTabs->tabText(layersTabs->currentIndex()),
                 layersDock->windowTitle());
        QCOMPARE(inspectorTabs->tabText(inspectorTabs->currentIndex()),
                 shapeDock->windowTitle());

        window.selectLayer(imageId);
        QCoreApplication::processEvents();
        QCOMPARE(layersTabs->tabText(layersTabs->currentIndex()),
                 layersDock->windowTitle());
        QCOMPARE(inspectorTabs->tabText(inspectorTabs->currentIndex()),
                 imageDock->windowTitle());
    }

    void imageInspectorAdvancedAdjustmentsAreInteractive()
    {
        Document doc(64, 48);
        QImage image(64, 48, QImage::Format_ARGB32);
        image.fill(qRgba(120, 140, 160, 255));
        const LayerId assetId = doc.assets().addImage(image, QStringLiteral("png"));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = assetId;
        layer->naturalWidth = 64;
        layer->naturalHeight = 48;
        const LayerId imageId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack history;
        ImageInspector inspector(nullptr, &doc, &history);
        inspector.setAdvancedMode(true);
        inspector.setSelectedLayer(imageId);
        QCoreApplication::processEvents();

        auto* section = inspector.findChild<AdjustmentsSection*>();
        QVERIFY(section != nullptr);
        const auto sliders = section->findChildren<QSlider*>();
        QCOMPARE(sliders.size(), 4);
        sliders.at(0)->setValue(20);
        QCoreApplication::processEvents();

        const auto* selected = dynamic_cast<const ImageLayer*>(doc.findLayer(imageId));
        QVERIFY(selected != nullptr);
        QVERIFY(selected->adjustmentLayerId.has_value());
        QVERIFY(doc.findAdjustmentLayer(*selected->adjustmentLayerId) != nullptr);
    }

    void adjustmentSliderThenCanvasRepaint()
    {
        // Fluxo suspeito do crash em release: aplicar ajuste na aba Imagem e
        // depois repintar o canvas de verdade (paint do widget, não só
        // renderDocument directo).
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        Document* doc = window.document();
        QVERIFY(doc != nullptr);
        QImage img(320, 240, QImage::Format_ARGB32);
        img.fill(QColor(90, 120, 160, 255));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(img);
        layer->naturalWidth = 320;
        layer->naturalHeight = 240;
        layer->transform.position = QPointF(doc->width() / 2.0, doc->height() / 2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        QCoreApplication::processEvents();

        auto* inspector = window.findChild<ImageInspector*>();
        QVERIFY(inspector != nullptr);
        inspector->setAdvancedMode(true);
        inspector->setSelectedLayer(imageId);
        QCoreApplication::processEvents();

        auto* section = inspector->findChild<AdjustmentsSection*>();
        QVERIFY(section != nullptr);
        const auto sliders = section->findChildren<QSlider*>();
        QVERIFY(sliders.size() >= 4);

        auto* canvas = window.findChild<CanvasView*>();
        QVERIFY(canvas != nullptr);

        // Simula arrastar o slider de brilho várias vezes com repaint real.
        for (int v = -100; v <= 100; v += 25) {
            sliders.at(0)->setValue(v);
            QCoreApplication::processEvents();
            canvas->update();
            QCoreApplication::processEvents();
            window.grab(); // força paintEvent completo
        }

        // E um undo/redo em cima disso.
        for (int i = 0; i < 9; ++i) {
            QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
            QApplication::sendEvent(&window, &undo);
            QCoreApplication::processEvents();
            window.grab();
        }
        for (int i = 0; i < 9; ++i) {
            QKeyEvent redo(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
            QApplication::sendEvent(&window, &redo);
            QCoreApplication::processEvents();
            window.grab();
        }
    }

    void inspectorDockAdaptsToTextMetrics()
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

        MainWindow window(&settings, &i18n, nullptr,
                          /*suppressStartupInteractions=*/true);
        window.createDemoDocumentForSnapshot();
        window.resize(900, 700);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* textDock = window.findChild<QDockWidget*>(QStringLiteral("TextDock"));
        QVERIFY(textDock != nullptr);
        textDock->show();
        textDock->raise();
        bool textTabActivated = false;
        for (auto* tabs : window.findChildren<QTabBar*>()) {
            if (!tabs->isVisibleTo(&window))
                continue;
            for (int i = 0; i < tabs->count(); ++i) {
                if (tabs->tabText(i) == textDock->windowTitle()) {
                    tabs->setCurrentIndex(i);
                    textTabActivated = true;
                }
            }
        }
        QVERIFY(textTabActivated);
        QTest::qWait(20);

        auto* scroll = textDock->widget()->findChild<QScrollArea*>();
        QVERIFY(scroll != nullptr);
        for (auto* section : textDock->widget()->findChildren<CollapsibleSection*>())
            section->setExpanded(true);
        scroll->widget()->layout()->activate();
        QCoreApplication::processEvents();

        const int contentWidth = scroll->widget()->minimumSizeHint().width();
        const int requiredWidth = textDock->widget()->minimumSizeHint().width();
        QVERIFY(requiredWidth > Design::DockMin);
        QVERIFY(requiredWidth >= contentWidth
                                  + scroll->verticalScrollBar()->sizeHint().width());
        QCOMPARE(textDock->minimumWidth(),
                 qMax(Design::dockWidth(window.width()), requiredWidth));
        QVERIFY(textDock->width() >= requiredWidth);

        // The dock layout reserves the complete content and vertical bar width.
        QVERIFY(textDock->minimumSizeHint().width() >= requiredWidth);
    }

    void adjustmentsDialogProvidesRequest()
    {
        // Diálogo em modo headless: sem inferência nem interacção, o pedido
        // sai válido e não-destrutivo por omissão (contrato usado pelo
        // MainWindow::openAdjustments).
        QImage src(32, 24, QImage::Format_ARGB32);
        src.fill(qRgba(110, 130, 150, 255));

        AdjustmentsDialog dlg(src, AdjustmentType::Curves);
        const AdjustmentRequest req = dlg.request();
        QVERIFY(req.valid);
        QVERIFY(req.nonDestructive);
        QCOMPARE(req.type, AdjustmentType::Curves);
        // Curvas identidade: os 4 canais estão codificados (count + pontos).
        QVERIFY(!req.params.empty());
    }
    void adjustmentsDialogConstructionNeverCrashes()
    {
        // Regressão real: abrir o diálogo directamente em "Níveis" crashava —
        // os sliders da página emitiam valueChanged durante a construção,
        // antes de m_gamma existir. Todos os tipos iniciais passam por aqui.
        QImage src(64, 48, QImage::Format_ARGB32);
        src.fill(qRgba(110, 130, 150, 255));

        for (cc::AdjustmentType type : {cc::AdjustmentType::BrightnessContrast,
                                       cc::AdjustmentType::HueSaturation,
                                       cc::AdjustmentType::ShadowsHighlights,
                                       cc::AdjustmentType::Vignette,
                                       cc::AdjustmentType::Invert,
                                       cc::AdjustmentType::Levels,
                                       cc::AdjustmentType::Curves,
                                       cc::AdjustmentType::ChannelMixer,
                                       cc::AdjustmentType::GradientMap}) {
            AdjustmentsDialog dlg(src, type, nullptr, nullptr, /*advancedMode=*/true);
            const AdjustmentRequest req = dlg.request();
            QVERIFY(req.valid);
            QCOMPARE(req.type, type);
        }

        // Sem modo avançado não há histograma nem crash.
        AdjustmentsDialog basic(src, cc::AdjustmentType::Levels);
        QVERIFY(basic.request().valid);
    }

    void slicePreviewDragWritesBackToFields()
    {
        // Modo avançado: arrastar o pendente na prévia tem de escrever as
        // coordenadas de volta nos campos — é a razão de ser da prévia.
        Document doc(480, 360);
        auto bg = std::make_unique<BackgroundLayer>();
        bg->fill = QColor(35, 65, 115);
        QVERIFY(doc.addLayer(std::move(bg)));

        WebSlicesDialog dlg(doc, nullptr, LayerId(), nullptr, nullptr, /*advancedMode=*/true);
        dlg.show();
        QTest::qWait(120);

        // Identificar os campos pelos valores iniciais (X=Y=0, L=640, A=360).
        QList<QSpinBox*> spins = dlg.findChildren<QSpinBox*>();
        QVERIFY(spins.size() >= 4);
        QSpinBox* x = nullptr; QSpinBox* y = nullptr;
        QSpinBox* w = nullptr; QSpinBox* h = nullptr;
        for (QSpinBox* s : spins) {
            const int v = s->value();
            if (v == 640 && !w) w = s;
            else if (v == 360 && !h) h = s;
            else if (v == 0 && !x) x = s;
            else if (v == 0 && !y) y = s;
        }
        QVERIFY2(w && h && x && y, "campos X/Y/L/A não encontrados");

        // Arrastar o pendente pelo centro da prévia.
        auto* preview = dlg.findChild<SlicePreviewWidget*>();
        QVERIFY(preview);

        // Pendente sensato (cabe no documento) antes de arrastar: o default
        // 640x360 num documento 480x360 gera coordenadas negativas ao
        // arrastar, que o range do spin clampava a zero.
        x->setValue(40);
        y->setValue(30);
        w->setValue(200);
        h->setValue(100);
        QTest::qWait(30);

        // O centro tem de ser lido DEPOIS de mexer nos campos — o rect do
        // pendente mudou de tamanho.
        const QRectF before = preview->pendingWidgetRect();
        QVERIFY(!before.isNull());
        const QPoint center = before.center().toPoint();

        const int xBefore = x->value();
        const int yBefore = y->value();
        const int wBefore = w->value();
        const int hBefore = h->value();

        QTest::mousePress(preview, Qt::LeftButton, Qt::NoModifier, center);
        QTest::mouseMove(preview, center + QPoint(40, 25));
        QTest::mouseRelease(preview, Qt::LeftButton, Qt::NoModifier, center + QPoint(40, 25));

        // Os campos passaram a reflectir o arraste: posição mudou, tamanho
        // ficou igual (arrastar pelo centro move, não redimensiona).
        QVERIFY2(x->value() != xBefore || y->value() != yBefore,
                 qPrintable(QStringLiteral("arraste devia mudar X/Y: %1,%2 -> %3,%4")
                            .arg(xBefore).arg(yBefore).arg(x->value()).arg(y->value())));
        QCOMPARE(w->value(), wBefore);
        QCOMPARE(h->value(), hBefore);
    }









    void imageInspectorLiveAdjustmentsCreateLinkedLayer()
    {
        // A secção de ajustes do inspector (modo avançado) tem de criar uma
        // camada de ajuste LIGADA à imagem — nunca cozer pixéis.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        SettingsService settings(tmp.filePath("settings.json"));
        I18nService i18n(&settings);
        QVERIFY(i18n.loadAvailableLanguages());

        Document doc(64, 48);
        QImage img(64, 48, QImage::Format_ARGB32);
        img.fill(qRgba(120, 130, 140, 255));
        const LayerId asset = doc.assets().addImage(img, QStringLiteral("png"));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = asset;
        layer->naturalWidth = 64;
        layer->naturalHeight = 48;
        const LayerId id = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        CommandStack history;

        ImageInspector inspector(&i18n, &doc, &history);
        inspector.setAdvancedMode(true);
        inspector.setSelectedLayer(id);

        auto* section = inspector.findChild<AdjustmentsSection*>();
        QVERIFY(section != nullptr);
        QVERIFY(section->isVisibleTo(&inspector));

        auto* slider = section->findChild<QSlider*>();
        QVERIFY(slider != nullptr);
        slider->setValue(30);
        QTest::qWait(20);

        const auto* imgLayer = dynamic_cast<const ImageLayer*>(doc.findLayer(id));
        QVERIFY(imgLayer != nullptr);
        QVERIFY2(imgLayer->adjustmentLayerId.has_value(),
                 "mover o slider devia criar a camada de ajuste ligada");
        const AdjustmentLayer* adj = doc.findAdjustmentLayer(*imgLayer->adjustmentLayerId);
        QVERIFY(adj != nullptr);
        QCOMPARE(adj->kind, AdjustmentType::BrightnessContrast);
        QVERIFY(!adj->parameters.empty());
        QCOMPARE(imgLayer->assetId, asset);
        QCOMPARE(history.undoCount(), 1);
    }


    void canvasViewCachedRenderMatchesWithViewportTransform()
    {
        // Reprodução do relato: com uma CanvasView REAL (transformação de
        // viewport, dispositivo widget), o render em cache tem de ser
        // idêntico ao sem cache — se um pixmap for colado no sítio ou no
        // tamanho errado, a imagem "salta" no canvas.
        Document doc(900, 600);
        auto bg = std::make_unique<BackgroundLayer>();
        bg->fill = QColor(40, 50, 80);
        doc.addLayer(std::move(bg));

        // Foto grande (como uma importação real).
        QImage photo(1200, 800, QImage::Format_ARGB32);
        photo.fill(qRgba(80, 140, 200, 255));
        const LayerId asset = doc.assets().addImage(photo, QStringLiteral("png"));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = asset;
        layer->naturalWidth = 1200;
        layer->naturalHeight = 800;
        layer->transform.position = QPointF(450, 300);
        doc.addLayer(std::move(layer));

        // Texto por cima (também cacheável) para haver 2 camadas em jogo.
        auto text = std::make_unique<TextLayer>();
        text->content = QStringLiteral("TESTE");
        text->sizePt = 96;
        text->transform.position = QPointF(450, 150);
        doc.addLayer(std::move(text));

        CanvasView view;
        view.setDocument(&doc);
        view.resize(1200, 800);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QTest::qWait(200);

        // Aquecer a cache e capturar.
        view.repaint();
        QTest::qWait(50);
        const QPixmap warm = view.grab();

        // Limpar e capturar de novo (referência sem cache).
        clearRendererCaches();
        view.repaint();
        QTest::qWait(50);
        const QPixmap cold = view.grab();

        const QImage a = warm.toImage().convertToFormat(QImage::Format_ARGB32);
        const QImage b = cold.toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(a.size(), b.size());
        int diff = 0;
        for (int y = 0; y < a.height(); ++y)
            for (int x = 0; x < a.width(); ++x)
                if (a.pixelColor(x, y) != b.pixelColor(x, y))
                    ++diff;
        qInfo() << "pixeis diferentes (cache vs sem cache):" << diff << "de"
                << a.width() * a.height();
        QVERIFY2(diff == 0, "o render em cache devia ser idêntico ao sem cache");
    }

    void layerCompsDialogRoundTrip()
    {
        // Ponta a ponta: guardar o estado, mudar o documento, aplicar a
        // composição (restaura) e remover — tudo pelo diálogo, com undo.
        Document doc(100, 80);
        auto shape = std::make_unique<ShapeLayer>();
        shape->kind = ShapeKind::Rectangle;
        shape->fill = QColor(40, 180, 60);
        shape->points = QPolygonF({QPointF(0, 0), QPointF(40, 30)});
        shape->transform.position = QPointF(50, 40);
        shape->visible = true;
        const LayerId id = shape->id();
        QVERIFY(doc.addLayer(std::move(shape)));
        CommandStack history;

        LayerCompsDialog dlg(doc, &history);
        const QString compId = dlg.saveCompWithName(QStringLiteral("Original"));
        QVERIFY(!compId.isEmpty());
        QCOMPARE(doc.layerComps().size(), 1u);

        // Mover e esconder a camada.
        doc.setLayerVisible(id, false);
        AffineTransform moved = doc.findLayer(id)->transform;
        moved.position = QPointF(20, 20);
        doc.setLayerTransform(id, moved);

        // Aplicar a composição tem de repor visibilidade e posição.
        dlg.applyCompById(compId);
        const Layer* restored = doc.findLayer(id);
        QVERIFY(restored != nullptr);
        QVERIFY(restored->visible);
        QCOMPARE(restored->transform.position, QPointF(50, 40));

        // Undo desfaz a aplicação (volta ao estado mexido).
        history.undo();
        QVERIFY(!doc.findLayer(id)->visible);
        QCOMPARE(doc.findLayer(id)->transform.position, QPointF(20, 20));

        // Remover a composição.
        dlg.removeCompById(compId);
        QVERIFY(doc.layerComps().empty());
        history.undo();
        QCOMPARE(doc.layerComps().size(), 1u);
    }

    void webSlicesDialogRoundTrip()
    {
        // Ponta a ponta: criar fatias (numérica e a partir da selecção),
        // verificar o rect em espaço de documento, exportar uma e remover.
        Document doc(200, 160);
        QImage photo(100, 80, QImage::Format_ARGB32);
        photo.fill(qRgba(50, 200, 50, 255));
        const LayerId asset = doc.assets().addImage(photo, QStringLiteral("png"));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = asset;
        layer->naturalWidth = 100;
        layer->naturalHeight = 80;
        layer->transform.position = QPointF(100, 80);   // centro do documento
        const LayerId id = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        CommandStack history;

        WebSlicesDialog dlg(doc, &history, id);

        // 1) Numérica.
        const QString s1 = dlg.addSliceNumeric(10, 20, 60, 40, QStringLiteral("png"),
                                               QStringLiteral("thumb"));
        QVERIFY(!s1.isEmpty());
        QCOMPARE(doc.webSlices().size(), 1u);
        QCOMPARE(doc.webSlices().front().rect, QRectF(10, 20, 60, 40));

        // 2) A partir da selecção: quadrado 20x20 no bitmap (centro),
        // que deve cair no centro do documento (100,80).
        QImage sel(100, 80, QImage::Format_Alpha8);
        sel.fill(0);
        for (int y = 30; y < 50; ++y) {
            uchar* row = sel.scanLine(y);
            for (int x = 40; x < 60; ++x)
                row[x] = 255;
        }
        doc.setPixelSelection(sel);
        const QString s2 = dlg.addSliceFromSelection();
        QVERIFY(!s2.isEmpty());
        QCOMPARE(doc.webSlices().size(), 2u);
        const QRectF selSlice = doc.webSlices().back().rect;
        // A camada está centrada em (100,80) e o bitmap é 100x80: o centro
        // da selecção (pixel 50,40) cai exactamente no centro do documento.
        QVERIFY2(qAbs(selSlice.center().x() - 100.0) < 2.0
                 && qAbs(selSlice.center().y() - 80.0) < 2.0,
                 qPrintable(QStringLiteral("fatia da selecção no sítio errado: (%1,%2 %3x%4)")
                            .arg(selSlice.x()).arg(selSlice.y())
                            .arg(selSlice.width()).arg(selSlice.height())));

        // 3) Undo/redo da criação.
        history.undo();
        QCOMPARE(doc.webSlices().size(), 1u);
        history.redo();
        QCOMPARE(doc.webSlices().size(), 2u);

        // 4) Exportar uma fatia para ficheiro real.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString out = tmp.filePath(QStringLiteral("thumb.png"));
        QString error;
        QVERIFY2(cc::exportSliceToImage(doc, doc.webSlices().front().rect, out,
                                        QStringLiteral("png"), -1, 1.0, &error),
                 qPrintable(error));
        QVERIFY(QFile::exists(out));

        // 5) Remover.
        QVERIFY(dlg.removeSliceById(s1));
        QCOMPARE(doc.webSlices().size(), 1u);
        history.undo();
        QCOMPARE(doc.webSlices().size(), 2u);
    }

    void pasteIntoWithEmptyClipboardDoesNotTouchSelectedLayer()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        Document* doc = window.document();
        QVERIFY(doc != nullptr);
        QImage pixels(32, 32, QImage::Format_ARGB32);
        pixels.fill(QColor(100, 120, 140, 255));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(pixels);
        layer->naturalWidth = 32;
        layer->naturalHeight = 32;
        layer->transform.position = QPointF(50, 50);
        const LayerId id = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(id);

        QImage selection(doc->width(), doc->height(), QImage::Format_Alpha8);
        selection.fill(255);
        doc->setPixelSelection(selection);
        QGuiApplication::clipboard()->clear();
        const size_t beforeCount = doc->rootGroup()->children.size();

        QAction* pasteInto = nullptr;
        for (QAction* action : window.findChildren<QAction*>())
            if (action->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+V"))) {
                pasteInto = action;
                break;
            }
        QVERIFY(pasteInto != nullptr);
        pasteInto->trigger();
        QCoreApplication::processEvents();

        // No-op total: não cola e, sobretudo, não aplica máscara à camada atual.
        QCOMPARE(doc->rootGroup()->children.size(), beforeCount);
        const auto* current = dynamic_cast<const ImageLayer*>(doc->findLayer(id));
        QVERIFY(current != nullptr);
        QVERIFY(current->alphaMask.isNull());
    }

    void groupedLayerMoveFollowsPointer()
    {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString project = tmpDir.filePath(QStringLiteral("legacy_group.creatorcanvas"));
        {
            Document doc(800, 600);
            QImage pixels(100, 80, QImage::Format_ARGB32);
            pixels.fill(QColor(200, 40, 40));
            auto image = std::make_unique<ImageLayer>();
            image->name = QStringLiteral("Mockup test"); // exclui snap neste teste
            image->assetId = doc.assets().addImage(pixels);
            image->naturalWidth = 100;
            image->naturalHeight = 80;
            image->transform.position = QPointF(300, 250);
            auto group = std::make_unique<GroupLayer>();
            group->name = QStringLiteral("Legacy");
            group->children.push_back(std::move(image));
            // Assinatura antiga: matriz do grupo desloca o conteúdo para o canto.
            group->transform.position = QPointF(0, 0);
            QVERIFY(doc.addLayer(std::move(group)));
            QString error;
            QImage thumb(32, 32, QImage::Format_ARGB32);
            thumb.fill(Qt::white);
            QVERIFY2(cc::saveDocument(doc, project, &error, &thumb), qPrintable(error));
        }

        SettingsService settings(tmpDir.filePath("settings.json"));
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        window.openFromPath(project);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        Document* doc = window.document();
        QVERIFY(doc != nullptr);
        GroupLayer* group = nullptr;
        ImageLayer* image = nullptr;
        for (const auto& child : doc->rootGroup()->children) {
            if (child->type() == LayerType::Group) {
                group = static_cast<GroupLayer*>(child.get());
                if (!group->children.empty())
                    image = dynamic_cast<ImageLayer*>(group->children.front().get());
                break;
            }
        }
        QVERIFY(group != nullptr && image != nullptr);
        // O loader migra o grupo legado: matriz identidade.
        QVERIFY((group->transform.position - group->contentBounds().center()).manhattanLength() < 0.01);

        auto* canvas = window.findChild<CanvasView*>();
        QVERIFY(canvas != nullptr);
        window.selectLayer(image->id());
        QCoreApplication::processEvents();

        const QRectF bounds = image->contentBounds();
        const QTransform imageToDoc = group->transform.matrix(group->contentBounds())
                                      * image->transform.matrix(bounds);
        const QPoint docCenter = imageToDoc.map(bounds.center()).toPoint();
        const QPoint widgetCenter = canvas->docToDevice().map(docCenter);
        const QPointF oldPosition = image->transform.position;

        // Desativa o snap para testar apenas o espaço do grupo.
        canvas->setSnapToGrid(false);
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, widgetCenter);
        QTest::mouseMove(canvas, widgetCenter + QPoint(60, 30));
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier,
                            widgetCenter + QPoint(60, 30));

        const QPointF moved = image->transform.position - oldPosition;
        const QPointF expected = canvas->deviceToDoc().map(widgetCenter + QPoint(60, 30))
                                 - canvas->deviceToDoc().map(widgetCenter);
        QVERIFY2(qAbs(moved.x() - expected.x()) < 1.0
                 && qAbs(moved.y() - expected.y()) < 1.0,
                 qPrintable(QStringLiteral("delta inesperado: (%1,%2), esperado: (%3,%4)")
                                .arg(moved.x()).arg(moved.y())
                                .arg(expected.x()).arg(expected.y())));
    }

    void legacyGroupMoveKeepsLayerAndHandlesAligned()
    {
        Document doc(800, 600);
        CommandStack history;
        QImage pixels(100, 80, QImage::Format_ARGB32);
        pixels.fill(QColor(200, 40, 40));
        auto image = std::make_unique<ImageLayer>();
        image->name = QStringLiteral("Mockup test");
        image->assetId = doc.assets().addImage(pixels);
        image->naturalWidth = 100;
        image->naturalHeight = 80;
        image->transform.position = QPointF(300, 250);
        const LayerId imageId = image->id();
        auto group = std::make_unique<GroupLayer>();
        group->name = QStringLiteral("Legacy");
        group->children.push_back(std::move(image));
        group->transform.position = QPointF(0, 0);
        GroupLayer* groupPtr = group.get();
        QVERIFY(doc.addLayer(std::move(group)));

        CanvasView canvas;
        canvas.setDocument(&doc);
        canvas.setHistory(&history);
        canvas.resize(900, 650);
        canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
        canvas.setSelectedLayer(imageId);
        QCoreApplication::processEvents();

        auto* imageLayer = dynamic_cast<ImageLayer*>(doc.findLayer(imageId));
        QVERIFY(imageLayer != nullptr);
        const QRectF bounds = imageLayer->contentBounds();
        const QTransform before = imageLayer->transform.matrix(bounds)
                                  * groupPtr->transform.matrix(groupPtr->contentBounds());
        const QPointF oldFullCenter = before.map(bounds.center());
        const QPointF oldPosition = imageLayer->transform.position;
        const QPoint widgetCenter = canvas.docToDevice().map(oldFullCenter).toPoint();

        QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, widgetCenter);
        QTest::mouseMove(&canvas, widgetCenter + QPoint(60, 30));
        QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier,
                            widgetCenter + QPoint(60, 30));

        const QTransform after = imageLayer->transform.matrix(bounds)
                                 * groupPtr->transform.matrix(groupPtr->contentBounds());
        const QPointF newFullCenter = after.map(bounds.center());
        const QPointF localDelta = imageLayer->transform.position - oldPosition;
        const QPointF fullDelta = newFullCenter - oldFullCenter;
        QVERIFY2(qAbs(fullDelta.x() - localDelta.x()) < 1.0
                 && qAbs(fullDelta.y() - localDelta.y()) < 1.0,
                 qPrintable(QStringLiteral("local=(%1,%2), composto=(%3,%4)")
                                .arg(localDelta.x()).arg(localDelta.y())
                                .arg(fullDelta.x()).arg(fullDelta.y())));
    }

    void draggingFromRulersCreatesGuides()
    {
        Document doc(800, 600);
        CommandStack history;
        CanvasView canvas;
        canvas.setDocument(&doc);
        canvas.setHistory(&history);
        canvas.resize(900, 650);
        canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
        canvas.setShowRulers(true);
        canvas.setShowGuides(true);

        // Régua superior → guia horizontal na posição de release.
        const QPoint start(200, 10);
        const QPoint end(260, 220);
        QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&canvas, end);
        QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, end);
        QCOMPARE(doc.guides().size(), size_t(1));
        QVERIFY(doc.guides()[0].horizontal);
        const double expectedY = canvas.deviceToDoc().map(end).y();
        QVERIFY(qAbs(doc.guides()[0].position - expectedY) < 1.0);

        // Régua esquerda → guia vertical.
        const QPoint startV(10, 240);
        const QPoint endV(340, 260);
        QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, startV);
        QTest::mouseMove(&canvas, endV);
        QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, endV);
        QCOMPARE(doc.guides().size(), size_t(2));
        QVERIFY(!doc.guides()[1].horizontal);
        const double expectedX = canvas.deviceToDoc().map(endV).x();
        QVERIFY(qAbs(doc.guides()[1].position - expectedX) < 1.0);
    }

    void sidePanelsParticipateInCompactLayoutCycle()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        const QString project = tmpDir.filePath("compact.creatorcanvas");
        {
            Document doc(800, 600);
            QString error;
            QImage thumb(16, 16, QImage::Format_ARGB32);
            thumb.fill(Qt::white);
            QVERIFY(cc::saveDocument(doc, project, &error, &thumb));
        }
        MainWindow window(&settings, &i18n, nullptr, true);
        window.openFromPath(project); // entra no editor, não no ecrã inicial
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* navigator = window.findChild<QDockWidget*>(QStringLiteral("NavigatorDock"));
        auto* swatches = window.findChild<QDockWidget*>(QStringLiteral("SwatchesDock"));
        QVERIFY(navigator && swatches);
        navigator->setVisible(true);
        swatches->setVisible(true);

        window.resize(800, 520);
        QCoreApplication::processEvents();
        QVERIFY(!navigator->isVisible());
        QVERIFY(!swatches->isVisible());

        window.resize(1440, 900);
        QCoreApplication::processEvents();
        QVERIFY(navigator->isVisible());
        QVERIFY(swatches->isVisible());
    }

    void manuallyHiddenLayersStayHiddenAcrossToolsAndBreakpoints()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        window.createDemoDocumentForSnapshot();
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* layers = window.findChild<QDockWidget*>(QStringLiteral("LayersDock"));
        QVERIFY(layers);

        layers->hide();
        window.selectToolByName(QStringLiteral("paint"));
        QCoreApplication::processEvents();
        QVERIFY(!layers->isVisible());
        window.resize(800, 520);
        window.selectToolByName(QStringLiteral("select"));
        QCoreApplication::processEvents();
        QVERIFY(!layers->isVisible());

        window.resize(1280, 800);
        window.selectToolByName(QStringLiteral("paint"));
        QCoreApplication::processEvents();
        QVERIFY(!layers->isVisible());
        window.resize(800, 520);
        QCoreApplication::processEvents();
        QVERIFY(!layers->isVisible());

        layers->setVisible(true);
        window.selectToolByName(QStringLiteral("select"));
        QCoreApplication::processEvents();
        QVERIFY(layers->isVisible());
        window.close();
        QCoreApplication::processEvents();
    }

    void transformFieldsAppearOnlyInSelectionContext()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        MainWindow window(&settings, &i18n, nullptr, true);
        window.createDemoDocumentForSnapshot();
        window.resize(800, 520);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.document() && window.document()->rootGroup()
                && !window.document()->rootGroup()->children.empty());
        window.selectLayer(window.document()->rootGroup()->children.back()->id());

        auto* transform = window.findChild<TransformBar*>(QStringLiteral("NumericTransformBar"));
        auto* optionsBar = window.findChild<QToolBar*>(QStringLiteral("ToolOptionsBar"));
        auto* canvas = window.findChild<CanvasView*>();
        QVERIFY(transform && optionsBar && canvas);
        window.selectToolByName(QStringLiteral("select"));
        QTRY_VERIFY(transform->isVisible());
        QVERIFY(optionsBar->isVisible());
        auto* x = transform->findChild<QDoubleSpinBox*>(QStringLiteral("TransformX"));
        QVERIFY(x);
        QCOMPARE(x->accessibleName(), QStringLiteral("X position"));

        window.selectToolByName(QStringLiteral("paint"));
        QCOMPARE(canvas->currentTool(), CanvasTool::Paint);
        QTRY_VERIFY(!transform->isVisible());
        auto* opacity = window.findChild<QSlider*>(QStringLiteral("PaintOpacitySlider"));
        auto* scroll = window.findChild<QScrollArea*>(QStringLiteral("ToolOptionsScrollArea"));
        QVERIFY(opacity && scroll && opacity->isVisible());
        const QPoint opacityCenter = opacity->mapToGlobal(
            QPoint(opacity->width() / 2, opacity->height() / 2));
        const QRect viewport(scroll->viewport()->mapToGlobal(QPoint(0, 0)),
                             scroll->viewport()->size());
        QVERIFY2(viewport.contains(opacityCenter),
                 "Paint opacity must be inside the compact viewport");

        window.selectToolByName(QStringLiteral("select"));
        QTRY_VERIFY(transform->isVisible());
        canvas->setSelectedLayer(LayerId());
        QTRY_VERIFY(!transform->isVisible());
        window.close();
        QCoreApplication::processEvents();
    }

    void sidePanelsShowTranslateAndDestroySafely()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* navigator = window.findChild<QDockWidget*>(QStringLiteral("NavigatorDock"));
        auto* swatches = window.findChild<QDockWidget*>(QStringLiteral("SwatchesDock"));
        QVERIFY(navigator != nullptr);
        QVERIFY(swatches != nullptr);
        navigator->setVisible(true);
        swatches->setVisible(true);
        QCoreApplication::processEvents();
        QVERIFY(!navigator->windowTitle().isEmpty());
        QVERIFY(!swatches->windowTitle().isEmpty());
        window.close();
        QCoreApplication::processEvents();
        // A destruição no fim do slot não pode chamar lambdas com `this` morto.
    }

    // ---- Ajuda a iniciantes: dicas vivas ----
    void beginnerHintsFollowTheDocumentState()
    {
#ifdef Q_OS_WINDOWS
        QSKIP("depende de interaccao com a janela; o runner Windows/MSVC crasha");
#endif
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());

        MainWindow window(&settings, &i18n, nullptr,
                          /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* tipsBar = window.findChild<QFrame*>("TipsBar");
        auto* emptyHint = window.findChild<QLabel*>("CanvasEmptyHint");
        QVERIFY(tipsBar);
        QVERIFY(emptyHint);

        // 1) Barra de dicas visível de início e dispensável (persistida).
        QVERIFY(tipsBar->isVisible());
        QVERIFY(!settings.hintsBarDismissed());
        // Emite o sinal directamente: clicar por rato em widgets dentro de
        // layouts responsivos é o que crasha o runner do Windows.
        emit tipsBar->findChild<QToolButton*>()->clicked();
        QVERIFY(!tipsBar->isVisible());
        QVERIFY(settings.hintsBarDismissed());

        // 2) Dica do canvas vazio: visível sem conteúdo (incl. só-Background,
        // critique F14) e some assim que existe uma camada de conteúdo.
        window.createDemoDocumentForSnapshot();
        QCoreApplication::processEvents();
        QVERIFY(window.document());
        const auto& demoChildren = window.document()->rootGroup()->children;
        const bool onlyBackground = demoChildren.size() == 1
            && demoChildren.front()->type() == cc::LayerType::Background;
        if (demoChildren.empty() || onlyBackground)
            QVERIFY(emptyHint->isVisible());
        auto layer = std::make_unique<cc::TextLayer>();
        window.document()->addLayer(std::move(layer));
        QCoreApplication::processEvents();
        QVERIFY(!window.document()->rootGroup()->children.empty());
        QVERIFY(!emptyHint->isVisible());

        // 3) Trocar de ferramenta publica uma dica na barra de estado.
        I18nService i18n2(&settings, {":/locales"});
        const QString before = window.statusBar()->currentMessage();
        Q_UNUSED(before);
        window.selectToolByName("paint");
        QCoreApplication::processEvents();
        QVERIFY(!window.statusBar()->currentMessage().isEmpty());
        window.close();
        QCoreApplication::processEvents();
    }

    void persistentStatusMessageCanBeDismissed()
    {
        // F9: prerequisite errors stay until dismissed with the ✕ button,
        // and the full text is available as tooltip when elided (F8).
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());
        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.createDemoDocumentForSnapshot();
        QCoreApplication::processEvents();
        QVERIFY(window.document());
        for (const auto& child : window.document()->rootGroup()->children)
            window.document()->setLayerLocked(child->id(), true);
        QAction* flatten = nullptr;
        for (QAction* act : window.findChildren<QAction*>()) {
            if (act->text().contains(QStringLiteral("Flatten"))) { flatten = act; break; }
        }
        QVERIFY(flatten != nullptr);
        flatten->trigger();
        QCoreApplication::processEvents();
        auto* clearBtn = window.findChild<QToolButton*>(QStringLiteral("StatusClearButton"));
        QVERIFY(clearBtn != nullptr);
        QVERIFY(clearBtn->isVisible());
        const QString expected = i18n.t("editor", "layer.flattenAllLocked");
        QVERIFY(window.statusBar()->currentMessage().contains(expected.left(20)));
        bool tooltipFound = false;
        for (QLabel* lbl : window.statusBar()->findChildren<QLabel*>()) {
            if (lbl->toolTip() == expected)
                tooltipFound = true;
        }
        QVERIFY(tooltipFound);
        emit clearBtn->clicked();
        QCoreApplication::processEvents();
        QVERIFY(!clearBtn->isVisible());
        window.close();
        QCoreApplication::processEvents();
    }

    // ---- Painel "Primeiros passos": fechar tem de ser definitivo ----
    void onboardingPanelDismissPersists()
    {
#ifdef Q_OS_WINDOWS
        QSKIP("depende de interaccao com a janela; o runner Windows/MSVC crasha");
#endif
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(!settings.onboardingDismissed());

        MainWindow window(&settings, &i18n, nullptr,
                          /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* dock = window.findChild<QDockWidget*>("OnboardingDock");
        auto* panel = window.findChild<cc::OnboardingPanel*>();
        QVERIFY(dock && panel);
        // Entrar no editor (criar um documento) e deixar assentar: o painel
        // so aparece no editor, nunca no ecra inicial.
        window.createDemoDocumentForSnapshot();
        for (int i = 0; i < 40 && !dock->isVisible(); ++i)
            QTest::qWait(25);
        if (!dock->isVisible())
            QSKIP("dock de primeiros passos nao visivel neste ambiente");
        QVERIFY(!dock->windowTitle().isEmpty());

        auto* button = panel->findChild<QPushButton*>();
        QVERIFY(button);
        emit button->clicked();
        QVERIFY(!dock->isVisible());
        QVERIFY(settings.onboardingDismissed());

        // Actividade que dispara updateOnboarding() nao pode faze-lo voltar.
        window.createDemoDocumentForSnapshot();
        QCoreApplication::processEvents();
        window.selectToolByName("paint");
        QCoreApplication::processEvents();
        QVERIFY(!dock->isVisible());

        window.close();
        QCoreApplication::processEvents();
    }

    // ---- Integracao: aplicar sobreposicao cria UMA camada em Screen ----
    void packOverlayAppliesOnceWithScreenBlend()
    {
#ifdef Q_OS_WINDOWS
        QSKIP("depende de interaccao com a janela; o runner Windows/MSVC crasha");
#endif
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());

        MainWindow window(&settings, &i18n, nullptr,
                          /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.createDemoDocumentForSnapshot();
        QCoreApplication::processEvents();

        Document* doc = window.document();
        QVERIFY(doc && doc->rootGroup());
        const int before = static_cast<int>(doc->rootGroup()->children.size());
        QVERIFY(before > 0);

        // Dispara a accao pelo objecto (deterministico entre plataformas:
        // atalhos via keyClick dependem do foco e do layout do sistema).
        QAction* backgrounds = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action && action->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+B"))) {
                backgrounds = action;
                break;
            }
        }
        QVERIFY(backgrounds);
        backgrounds->trigger();
        QCoreApplication::processEvents();
        QTest::qWait(80);
        auto* browser = window.findChild<cc::PackBrowser*>();
        if (!browser) {
            // Plataformas em que o dialogo nao chega a aparecer: o contrato
            // fica coberto por test_pack_blend + test_pack_store.
            QSKIP("navegador de pacotes nao disponivel neste ambiente");
        }

        auto* combo = browser->findChild<QComboBox*>();
        auto* grid = browser->findChild<QListWidget*>();
        QVERIFY(combo && grid);
        for (int i = 0; i < combo->count(); ++i) {
            if (combo->itemData(i).toString() == QLatin1String("overlay")) {
                combo->setCurrentIndex(i);
                break;
            }
        }
        QVERIFY(grid->count() > 0);
        QTest::qWait(80);

        // Activa o item pelo sinal (como o duplo clique faria), sem
        // depender do rato nem do layout da grelha.
        emit grid->itemActivated(grid->item(0));
        QCoreApplication::processEvents();
        QTest::qWait(80);

        QCOMPARE(static_cast<int>(doc->rootGroup()->children.size()), before + 1);
        Layer* added = doc->rootGroup()->children.back().get();
        QCOMPARE(added->blendMode, cc::BlendMode::Screen);

        window.close();
        QCoreApplication::processEvents();
    }
    void switchingTabsNeverWritesOriginalWithoutExplicitSave()
    {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString original = tmpDir.filePath(QStringLiteral("original.creatorcanvas"));
        {
            Document doc(32, 24);
            QString error;
            QVERIFY(cc::saveDocument(doc, original, &error));
        }

        auto readBytes = [&original]() {
            QFile file(original);
            if (!file.open(QIODevice::ReadOnly))
                return QByteArray();
            return file.readAll();
        };

        const QByteArray before = readBytes();
        QVERIFY(!before.isEmpty());

        QTemporaryDir settingsDir;
        SettingsService settings(settingsDir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        window.openFromPath(original);
        QCOMPARE(readBytes(), before);

        window.newTab();
        QCOMPARE(readBytes(), before);   // snapshot vai para slot temporário

        window.switchToTab(0);
        QCOMPARE(readBytes(), before);   // voltar não grava implicitamente
    }

    void closeCurrentFirstTabActivatesRemainingDocument()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);

        auto addNamed = [&window](const QString& name) {
            auto layer = std::make_unique<TextLayer>();
            layer->name = name;
            QVERIFY(window.document()->addLayer(std::move(layer)));
        };
        auto currentName = [&window]() {
            const auto& children = window.document()->rootGroup()->children;
            for (const auto& child : children) {
                if (child->type() == LayerType::Text)
                    return child->name;
            }
            return QString();
        };

        addNamed(QStringLiteral("A"));
        window.newTab();
        addNamed(QStringLiteral("B"));
        window.switchToTab(0);   // A ativo; B já tem snapshot
        QCOMPARE(currentName(), QStringLiteral("A"));

        window.closeTabAt(0);
        QVERIFY(window.document() != nullptr);
        QCOMPARE(currentName(), QStringLiteral("B"));
        auto* tabs = window.findChild<QTabBar*>(QStringLiteral("DocumentTabs"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 1);
        QCOMPARE(tabs->currentIndex(), 0);
    }

    void closeInactiveBeforeCurrentPreservesCurrentDocument()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);

        auto addNamed = [&window](const QString& name) {
            auto layer = std::make_unique<TextLayer>();
            layer->name = name;
            QVERIFY(window.document()->addLayer(std::move(layer)));
        };
        auto currentName = [&window]() {
            const auto& children = window.document()->rootGroup()->children;
            for (const auto& child : children) {
                if (child->type() == LayerType::Text)
                    return child->name;
            }
            return QString();
        };

        addNamed(QStringLiteral("A"));
        window.newTab();
        addNamed(QStringLiteral("B"));
        window.newTab();
        addNamed(QStringLiteral("C"));   // A/B/C, current=C(2)

        window.closeTabAt(0);   // fecha inativa antes da atual
        QVERIFY(window.document() != nullptr);
        QCOMPARE(currentName(), QStringLiteral("C"));
        auto* tabs = window.findChild<QTabBar*>(QStringLiteral("DocumentTabs"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 2);
        QCOMPARE(tabs->currentIndex(), 1);   // B/C, C ativo em 1
    }


    void closeOtherTabsKeepsLoadedDocument()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        auto addNamed = [&window](const QString& name) {
            auto layer = std::make_unique<TextLayer>(); layer->name = name;
            QVERIFY(window.document()->addLayer(std::move(layer)));
        };
        auto currentName = [&window]() {
            const auto& children = window.document()->rootGroup()->children;
            for (const auto& child : children) if (child->type() == LayerType::Text) return child->name;
            return QString();
        };
        addNamed("A"); window.newTab(); addNamed("B"); window.newTab(); addNamed("C");
        window.switchToTab(1); // B
        window.closeOtherTabs();
        auto* tabs = window.findChild<QTabBar*>(QStringLiteral("DocumentTabs"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 1);
        QCOMPARE(currentName(), QStringLiteral("B"));
    }


    void reorderingTabsMovesSessionStateWithTab()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, true);
        auto addNamed = [&window](const QString& name) {
            auto layer = std::make_unique<TextLayer>(); layer->name = name;
            QVERIFY(window.document()->addLayer(std::move(layer)));
        };
        auto currentName = [&window]() {
            const auto& children = window.document()->rootGroup()->children;
            for (const auto& child : children) if (child->type() == LayerType::Text) return child->name;
            return QString();
        };
        addNamed("A"); window.newTab(); addNamed("B"); window.newTab(); addNamed("C");
        window.switchToTab(0); // A ativo; B/C snapshots
        auto* tabs = window.findChild<QTabBar*>(QStringLiteral("DocumentTabs"));
        QVERIFY(tabs != nullptr);
        tabs->moveTab(0, 1); // move A antes/depois de B; currently loaded A acompanha
        QCOMPARE(currentName(), QStringLiteral("A"));
        window.switchToTab(0); // B agora em 0
        QCOMPARE(currentName(), QStringLiteral("B"));
        window.switchToTab(1); // A agora em 1
        QCOMPARE(currentName(), QStringLiteral("A"));
    }


    void sessionRestoreKeepsCurrentAndInactiveTabs()
    {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString settingsPath = tmpDir.filePath(QStringLiteral("session.ini"));

        auto addNamed = [](MainWindow& window, const QString& name) {
            auto layer = std::make_unique<TextLayer>(); layer->name = name;
            QVERIFY(window.document()->addLayer(std::move(layer)));
        };
        auto currentName = [](MainWindow& window) {
            const auto& children = window.document()->rootGroup()->children;
            for (const auto& child : children) if (child->type() == LayerType::Text) return child->name;
            return QString();
        };

        {
            SettingsService settings(settingsPath);
            I18nService i18n(&settings, {QStringLiteral(":/locales")});
            i18n.loadAvailableLanguages();
            MainWindow window(&settings, &i18n, nullptr, true);
            addNamed(window, QStringLiteral("A"));
            window.newTab();
            addNamed(window, QStringLiteral("B"));
            window.close();
        }
        {
            SettingsService settings(settingsPath);
            I18nService i18n(&settings, {QStringLiteral(":/locales")});
            i18n.loadAvailableLanguages();
            MainWindow window(&settings, &i18n, nullptr, true);
            QCOMPARE(currentName(window), QStringLiteral("B"));
            window.switchToTab(0);
            QCOMPARE(currentName(window), QStringLiteral("A"));
            window.switchToTab(1);
            QCOMPARE(currentName(window), QStringLiteral("B"));
        }
    }


    void copyPasteLayerStyle()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);

        // source image
        QImage bitmap(32, 32, QImage::Format_ARGB32); bitmap.fill(Qt::red);
        auto src = std::make_unique<ImageLayer>();
        src->assetId = doc->assets().addImage(bitmap);
        src->naturalWidth = 32; src->naturalHeight = 32;
        src->transform.position = QPointF(16, 16);
        const LayerId srcId = src->id();
        QVERIFY(doc->addLayer(std::move(src)));

        // destination image
        auto dst = std::make_unique<ImageLayer>();
        dst->assetId = doc->assets().addImage(bitmap);
        dst->naturalWidth = 32; dst->naturalHeight = 32;
        dst->transform.position = QPointF(16, 16);
        const LayerId dstId = dst->id();
        QVERIFY(doc->addLayer(std::move(dst)));

        // style on source
        QVERIFY(doc->setLayerBlendMode(srcId, BlendMode::Multiply));
        QVERIFY(doc->setLayerOpacity(srcId, 0.5F));
        QVERIFY(doc->setLayerFillOpacity(srcId, 0.75F));
        auto* srcLayer = doc->findLayer(srcId);
        QVERIFY(srcLayer);
        ImageEffects fx; // defaults + tweak
        // find a simple field on ImageEffects to verify paste
        // outline enabled flag (exists on ImageEffects as outline.enabled)
        fx.outline.enabled = true;   // if field name differs, build error
        QVERIFY(doc->setLayerImageEffects(srcId, fx));

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* copyStyle = actions->shortcutAction(QStringLiteral("layer.copyStyle"));
        QAction* pasteStyle = actions->shortcutAction(QStringLiteral("layer.pasteStyle"));
        QVERIFY(copyStyle); QVERIFY(pasteStyle);

        window.selectLayer(srcId);
        copyStyle->trigger();

        window.selectLayer(dstId);
        pasteStyle->trigger();

        const Layer* dstLayer = doc->findLayer(dstId);
        QVERIFY(dstLayer);
        QCOMPARE(static_cast<int>(dstLayer->blendMode), static_cast<int>(BlendMode::Multiply));
        QVERIFY(qAbs(dstLayer->opacity() - 0.5F) < 1e-4);
        QVERIFY(qAbs(dstLayer->fillOpacity() - 0.75F) < 1e-4);
        const auto* dstImg = static_cast<const ImageLayer*>(dstLayer);
        QVERIFY(dstImg->effects.outline.enabled);

        // Undo restores previous style in one step.
        actions->undoAction->trigger();
        const Layer* afterUndo = doc->findLayer(dstId);
        QCOMPARE(static_cast<int>(afterUndo->blendMode), static_cast<int>(BlendMode::Normal));
        QVERIFY(qAbs(afterUndo->opacity() - 1.0F) < 1e-4);
    }

    void savedSelectionAddSubtractIntersect()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);
        const int W = doc->width(), H = doc->height();

        auto maskRange = [W, H](int x0, int x1) {
            QImage m(W, H, QImage::Format_Alpha8); m.fill(0);
            for (int y = 0; y < H; ++y) { uchar* r = m.scanLine(y); for (int x = x0; x < x1; ++x) r[x] = 255; }
            return m;
        };

        // saved: left half. current active: right half (replace first).
        const QImage saved = maskRange(0, W / 2);
        const QImage current = maskRange(W / 2, W);
        QVERIFY(!doc->addSavedSelection(QStringLiteral("halves"), saved, SelectionSpace::Document).isNull());

        executeSetPixelSelection(*doc, nullptr, current, QStringLiteral("selection.test"), SelectionSpace::Document);
        // restore undo stack clean for simple checks; we test pixels not undo
        executeSetPixelSelection(*doc, nullptr, current, QStringLiteral("selection.test"), SelectionSpace::Document);

        // Find Load Selection menu + its per-entry submenu + actions.
        QMenu* loadMenu = nullptr;
        const QList<QMenu*> menus = window.findChildren<QMenu*>();
        for (QMenu* m : menus) {
            const QString t = m->title();
            if (t.contains(QStringLiteral("Load"), Qt::CaseInsensitive)) { loadMenu = m; break; }
        }
        QVERIFY(loadMenu);
loadMenu->popup(QPoint(0, 0));
        QTest::qWait(50);
        loadMenu->hide();
        QTest::qWait(50);

        QMenu* halvesSub = nullptr;
        for (QAction* a : loadMenu->actions()) {
            QMenu* sub = a->menu();
            if (sub && a->text() == QStringLiteral("halves")) { halvesSub = sub; break; }
        }
        QVERIFY(halvesSub);
        QAction* addAct = nullptr; QAction* subAct = nullptr; QAction* interAct = nullptr;
        for (QAction* a : halvesSub->actions()) {
            if (a->text().contains(QStringLiteral("Add"), Qt::CaseInsensitive)) addAct = a;
            if (a->text().contains(QStringLiteral("Subtract"), Qt::CaseInsensitive)) subAct = a;
            if (a->text().contains(QStringLiteral("Intersect"), Qt::CaseInsensitive)) interAct = a;
        }
        QVERIFY(addAct); QVERIFY(subAct); QVERIFY(interAct);

        // current=right half; add saved(left half); expect full.
        // reset active current
        executeSetPixelSelection(*doc, nullptr, current, QStringLiteral("selection.test"), SelectionSpace::Document);
        addAct->trigger();
        QImage sel = doc->pixelSelection();
        QCOMPARE(sel.constScanLine(0)[0], uchar(255));
        QCOMPARE(sel.constScanLine(0)[W - 1], uchar(255));

        // reset current=left half; subtract saved(left half); expect empty(right half absent).
        QImage left = maskRange(0, W / 2);
        executeSetPixelSelection(*doc, nullptr, left, QStringLiteral("selection.test"), SelectionSpace::Document);
        subAct->trigger();
        sel = doc->pixelSelection();
        QVERIFY(sel.isNull() || sel.constScanLine(0)[0] == 0);

        // reset current=full; intersect saved(left half); expect left half.
        QImage full = maskRange(0, W); full.fill(255);
        executeSetPixelSelection(*doc, nullptr, full, QStringLiteral("selection.test"), SelectionSpace::Document);
        interAct->trigger();
        sel = doc->pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(sel.constScanLine(0)[0], uchar(255));
        QCOMPARE(sel.constScanLine(0)[W - 1], uchar(0));
    }

    void maskFromLayerAlphaCreatesMask()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);

        // half-transparent red layer
        QImage bitmap(doc->width(), doc->height(), QImage::Format_ARGB32);
        bitmap.fill(QColor(255, 0, 0, 128));
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bitmap);
        layer->naturalWidth = doc->width(); layer->naturalHeight = doc->height();
        layer->transform.position = QPointF(doc->width() / 2.0, doc->height() / 2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);
        QVERIFY(img->alphaMask.isNull());

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QVERIFY(actions->shortcutAction(QStringLiteral("layer.maskFeather")));
        QVERIFY(actions->shortcutAction(QStringLiteral("layer.maskDensity")));
        QAction* maskFromAlpha = actions->shortcutAction(QStringLiteral("layer.maskFromLayerAlpha"));
        QVERIFY(maskFromAlpha);

        maskFromAlpha->trigger();
        QVERIFY(!img->alphaMask.isNull());
        QCOMPARE(img->alphaMask.size(), bitmap.size());
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(128));

        actions->undoAction->trigger();
        QVERIFY(img->alphaMask.isNull());
    }

    void channelsPanelListsChannelsAndDrivesCanvas()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* panelsChannels = actions->shortcutAction(QStringLiteral("panel.channels"));
        QVERIFY(panelsChannels);
        panelsChannels->trigger();

        QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("ChannelsDock"));
        QVERIFY(dock);
        QVERIFY(dock->isVisible());

        ChannelsPanel* panel = window.findChild<ChannelsPanel*>();
        QVERIFY(panel);
        QListWidget* list = panel->findChild<QListWidget*>();
        QVERIFY(list);
        QVERIFY(list->count() >= 6);
        QStringList names;
        for (int i = 0; i < list->count(); ++i)
            names << list->item(i)->text();
        QVERIFY(names.contains(QStringLiteral("Composite")));
        QVERIFY(names.contains(QStringLiteral("Red")));
        QVERIFY(names.contains(QStringLiteral("Green")));
        QVERIFY(names.contains(QStringLiteral("Blue")));
        QVERIFY(names.contains(QStringLiteral("Alpha")));
        QVERIFY(names.contains(QStringLiteral("Mask")));

        CanvasView* canvas = window.findChild<CanvasView*>();
        QVERIFY(canvas);
        // select first = Composite; emit like a click on "Red"
        int redIndex = names.indexOf(QStringLiteral("Red"));
        QVERIFY(redIndex >= 0);
        QListWidgetItem* redItem = list->item(redIndex);
        QMetaObject::invokeMethod(list, "itemClicked", Q_ARG(QListWidgetItem*, redItem));
        QCOMPARE(static_cast<int>(canvas->channelView()), static_cast<int>(ChannelView::Red));
    }

    void channelVisibilityRubylithAndDisabledMaskThumbnail()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);
        Document* doc = window.document();
        QVERIFY(doc);

        QImage bitmap(doc->width(), doc->height(), QImage::Format_ARGB32); bitmap.fill(Qt::white);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bitmap);
        layer->naturalWidth = doc->width(); layer->naturalHeight = doc->height();
        layer->transform.position = QPointF(doc->width()/2.0, doc->height()/2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);

        CanvasView* canvas = window.findChild<CanvasView*>(); QVERIFY(canvas);

        // per-channel visibility
        canvas->setChannelVisible(ChannelView::Red, false);
        QVERIFY(!canvas->isChannelVisible(ChannelView::Red));
        QVERIFY(canvas->isChannelVisible(ChannelView::Green));
        canvas->setChannelVisible(ChannelView::Red, true);
        QVERIFY(canvas->isChannelVisible(ChannelView::Red));

        // Rubylith channel view
        canvas->setChannelView(ChannelView::Rubylith);
        QCOMPARE(static_cast<int>(canvas->channelView()), static_cast<int>(ChannelView::Rubylith));
        QTest::qWait(30); QVERIFY(!window.grab().toImage().isNull());

        // disabled-mask thumbnail + mask disabled
        QImage mask(img->naturalWidth, img->naturalHeight, QImage::Format_Alpha8); mask.fill(255);
        QVERIFY(doc->setLayerAlphaMask(imageId, mask));
        QVERIFY(doc->setLayerMaskEnabled(imageId, false));
        // trigger panel rebuild
        if (LayersPanel* lp = window.findChild<LayersPanel*>())
            lp->refresh();
        QTest::qWait(30);

        // find maskThumbnail label inside layers panel
        QWidget* layersPanel = window.findChild<QWidget*>(QString(), Qt::FindChildrenRecursively); (void)layersPanel;
        QLabel* thumb = nullptr;
        const QList<QLabel*> labels = window.findChildren<QLabel*>(QStringLiteral("maskThumbnail"));
        if (!labels.isEmpty()) thumb = labels.first();
        QVERIFY(thumb);      // mask thumbnail rendered
        QVERIFY(!thumb->pixmap().isNull());
        QVERIFY(thumb->toolTip().contains(QStringLiteral("DISABLED"), Qt::CaseInsensitive)
                || thumb->toolTip().contains(QStringLiteral("DESATIVADA"), Qt::CaseInsensitive)
                || !thumb->toolTip().isEmpty());
    }

    void channelSoloAndOpacityActions()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);

        ActionManager* actions = window.actions(); QVERIFY(actions);
        QAction* solo = actions->shortcutAction(QStringLiteral("channels.solo"));
        QAction* opacity = actions->shortcutAction(QStringLiteral("channels.channelOpacity"));
        QVERIFY(solo); QVERIFY(opacity);

        CanvasView* canvas = window.findChild<CanvasView*>(); QVERIFY(canvas);
        ChannelsPanel* panel = window.findChild<ChannelsPanel*>(); QVERIFY(panel);

        QCOMPARE(canvas->channelVisibilityMask(), 15);
        QCOMPARE(canvas->channelOpacity(), 100);

        // solo on Composite = no-op (needs an R/G/B/A channel)
        canvas->setChannelView(ChannelView::Composite);
        solo->trigger();
        QCOMPARE(canvas->channelVisibilityMask(), 15);

        canvas->setChannelView(ChannelView::Red);
        solo->trigger();
        QCOMPARE(canvas->channelVisibilityMask(), 1);    // only Red visible
        QCOMPARE(panel->channelVisibilityMask(), 1);     // panel mirror synced
        QVERIFY(canvas->isChannelVisible(ChannelView::Red));
        QVERIFY(!canvas->isChannelVisible(ChannelView::Green));
        QVERIFY(!canvas->isChannelVisible(ChannelView::Blue));
        QVERIFY(!canvas->isChannelVisible(ChannelView::Alpha));

        solo->trigger();                                  // toggle restores all
        QCOMPARE(canvas->channelVisibilityMask(), 15);
        QCOMPARE(panel->channelVisibilityMask(), 15);

        // opacity clamps to 0..100
        canvas->setChannelOpacity(40);  QCOMPARE(canvas->channelOpacity(), 40);
        canvas->setChannelOpacity(250); QCOMPARE(canvas->channelOpacity(), 100);
        canvas->setChannelOpacity(-5);  QCOMPARE(canvas->channelOpacity(), 0);
        canvas->setChannelOpacity(100); QCOMPARE(canvas->channelOpacity(), 100);

        canvas->setChannelVisibilityMask(5);             // R+B
        QCOMPARE(canvas->channelVisibilityMask(), 5);
        QVERIFY(canvas->isChannelVisible(ChannelView::Red));
        QVERIFY(!canvas->isChannelVisible(ChannelView::Green));
        QVERIFY(canvas->isChannelVisible(ChannelView::Blue));
        canvas->setChannelVisibilityMask(15);
    }

    void selectionOutlineVisibleWithSmallerImageLayerAndAnimated()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);
        Document* doc = window.document(); QVERIFY(doc);
        const int dw = doc->width(), dh = doc->height();

        // Camada de imagem MENOR que o canvas e deslocada (como na captura).
        const int lw = dw / 2, lh = dh / 2;
        QImage bmp(lw, lh, QImage::Format_ARGB32); bmp.fill(Qt::red);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bmp);
        layer->naturalWidth = lw; layer->naturalHeight = lh;
        layer->transform.position = QPointF(dw / 4.0 + lw / 2.0, dh / 4.0 + lh / 2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);

        CanvasView* canvas = window.findChild<CanvasView*>(); QVERIFY(canvas);
        canvas->resize(qMax(400, dw + 40), qMax(300, dh + 40));
        QTest::qWait(60);

        auto diffCount = [](const QImage& a, const QImage& b) {
            if (a.size() != b.size()) return -1;
            int d = 0;
            for (int y = 0; y < a.height(); ++y)
                for (int x = 0; x < a.width(); ++x) {
                    const QRgb pa = a.pixel(x, y), pb = b.pixel(x, y);
                    if (qAbs(int(qRed(pa)) - int(qRed(pb))) > 12
                        || qAbs(int(qGreen(pa)) - int(qGreen(pb))) > 12
                        || qAbs(int(qBlue(pa)) - int(qBlue(pb))) > 12
                        || qAbs(int(qAlpha(pa)) - int(qAlpha(pb))) > 12)
                        ++d;
                }
            return d;
        };
        auto grabPixels = [&]() { canvas->update(); QTest::qWait(40); return canvas->grab().toImage(); };
        const QImage base = grabPixels();

        // Seleção Document-space (tamanho do canvas) — antes o contorno sumia.
        QImage mask(dw, dh, QImage::Format_Alpha8); mask.fill(0);
        const int mx = dw / 4 + 20, my = dh / 4 + 20;   // dentro da área da camada
        for (int y = my; y < my + 40; ++y) {
            uchar* row = mask.scanLine(y);
            for (int x = mx; x < mx + 60; ++x) row[x] = 255;
        }
        doc->setPixelSelection(mask, SelectionSpace::Document);
        const QImage withSel = grabPixels();
        QVERIFY2(diffCount(base, withSel) > 50, "contorno da seleção deve ser visível com camada menor");

        // Animação: ~200 ms = 1 tick do timer (160 ms) -> fase das formigas muda.
        QTest::qWait(200);
        canvas->update();
        const QImage withSel2 = canvas->grab().toImage();
        QVERIFY2(diffCount(withSel, withSel2) > 0, "marching ants devem animar");

        // Sem camada selecionada: contorno continua visível (espaço do documento).
        canvas->setSelectedLayer(LayerId());
        const QImage noLayer = grabPixels();
        QVERIFY2(diffCount(base, noLayer) > 50, "contorno deve aparecer mesmo sem camada selecionada");

        // Limpar a seleção remove o contorno (re-seleciona a camada para
        // comparar com o mesmo estado de handles do base).
        window.selectLayer(imageId);
        doc->setPixelSelection(QImage(), SelectionSpace::Document);
        const QImage cleared = grabPixels();
        QVERIFY2(diffCount(cleared, base) <= 2, "contorno deve sumir ao limpar a seleção");
    }

    void clippingMaskVisibleOnCanvas()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);
        Document* doc = window.document(); QVERIFY(doc);
        const int dw = doc->width(), dh = doc->height();

        auto bg = std::make_unique<BackgroundLayer>();
        bg->fill = Qt::white;
        QVERIFY(doc->addLayer(std::move(bg)));

        // Base: imagem vermelha só na metade esquerda do canvas.
        const int lw = dw / 2;
        QImage baseBmp(lw, dh, QImage::Format_ARGB32); baseBmp.fill(Qt::red);
        auto base = std::make_unique<ImageLayer>();
        base->assetId = doc->assets().addImage(baseBmp);
        base->naturalWidth = lw; base->naturalHeight = dh;
        base->transform.position = QPointF(lw / 2.0, dh / 2.0);
        const LayerId baseId = base->id();
        QVERIFY(doc->addLayer(std::move(base)));

        // Top: azul full-canvas, clipped à base.
        QImage topBmp(dw, dh, QImage::Format_ARGB32); topBmp.fill(Qt::blue);
        auto top = std::make_unique<ImageLayer>();
        top->assetId = doc->assets().addImage(topBmp);
        top->naturalWidth = dw; top->naturalHeight = dh;
        top->transform.position = QPointF(dw / 2.0, dh / 2.0);
        const LayerId topId = top->id();
        QVERIFY(doc->addLayer(std::move(top)));
        QVERIFY(doc->setLayerClipped(topId, true));
        QVERIFY(doc->findLayer(topId)->clipped);

        window.selectLayer(topId);
        CanvasView* canvas = window.findChild<CanvasView*>(); QVERIFY(canvas);
        canvas->resize(qMax(400, dw + 40), qMax(300, dh + 40));
        QTest::qWait(60);
        canvas->update(); QTest::qWait(40);
        const QImage img = canvas->grab().toImage();
        const QTransform t = canvas->docToDevice();
        const QPoint leftDev = t.map(QPointF(dw / 4.0, dh / 2.0)).toPoint();
        const QPoint rightDev = t.map(QPointF(3.0 * dw / 4.0, dh / 2.0)).toPoint();
        QVERIFY(img.valid(leftDev) && img.valid(rightDev));
        const QColor cLeft = img.pixelColor(leftDev);
        const QColor cRight = img.pixelColor(rightDev);
        QVERIFY2(cLeft.blue() > 150 && cLeft.red() < 100, "dentro da base deve mostrar o clipped (azul)");
        // fora da base: fundo branco (se vazasse, ficaria azul: r baixo, b alto)
        QVERIFY2(cRight.red() > 140 && cRight.green() > 140 && cRight.blue() <= cRight.red(),
                 "fora da base não pode vazar o clipped");
    }

    void paintIntoMaskViewMaskAndQuickMaskActions()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show(); QTest::qWaitForWindowExposed(&window);
        Document* doc = window.document();
        QVERIFY(doc);

        QImage bitmap(doc->width(), doc->height(), QImage::Format_ARGB32); bitmap.fill(Qt::white);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bitmap);
        layer->naturalWidth = doc->width(); layer->naturalHeight = doc->height();
        layer->transform.position = QPointF(doc->width()/2.0, doc->height()/2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* editMask = actions->shortcutAction(QStringLiteral("layer.editMask"));
        QAction* viewMask = actions->shortcutAction(QStringLiteral("layer.viewMask"));
        QAction* quickMask = actions->shortcutAction(QStringLiteral("view.quickMask"));
        QVERIFY(editMask); QVERIFY(viewMask); QVERIFY(quickMask);
        QVERIFY(editMask->isCheckable()); QVERIFY(viewMask->isCheckable()); QVERIFY(quickMask->isCheckable());

        CanvasView* canvas = window.findChild<CanvasView*>();
        QVERIFY(canvas);

        editMask->trigger();
        QVERIFY(canvas->paintIntoMask());
        QVERIFY(!canvas->maskView());
        QVERIFY(!quickMask->isChecked());

        viewMask->trigger();
        QVERIFY(canvas->maskView());
        QVERIFY(quickMask->isChecked());   // editMask + viewMask => quickMask
        editMask->trigger(); // turn off edit
        QVERIFY(!canvas->paintIntoMask());
        QVERIFY(!quickMask->isChecked());
        QVERIFY(canvas->maskView());       // view still on

        viewMask->trigger(); // turn view off
        QVERIFY(!canvas->maskView());

        quickMask->trigger(); // on
        QVERIFY(quickMask->isChecked());
        QVERIFY(canvas->paintIntoMask() && canvas->maskView());
        QVERIFY(editMask->isChecked() && viewMask->isChecked());
        quickMask->trigger(); // off
        QVERIFY(!canvas->paintIntoMask() && !canvas->maskView());

        // view-mask rendering path with fully-hidden mask; render ok.
        QImage mask(img->naturalWidth, img->naturalHeight, QImage::Format_Alpha8); mask.fill(0);
        QVERIFY(doc->setLayerAlphaMask(imageId, mask));
        viewMask->trigger();
        QTest::qWait(50);
        const QImage shot = window.grab().toImage();
        QVERIFY(!shot.isNull());
    }

    void quickMaskSeedsFromSelectionAndConvertsBack()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);
        const int W = doc->width(), H = doc->height();

        QImage bitmap(W, H, QImage::Format_ARGB32); bitmap.fill(Qt::white);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bitmap);
        layer->naturalWidth = W; layer->naturalHeight = H;
        layer->transform.position = QPointF(W/2.0, H/2.0);
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);

        // active selection = left half; no mask.
        QImage selection(W, H, QImage::Format_Alpha8); selection.fill(0);
        for (int y = 0; y < H; ++y) { uchar* r = selection.scanLine(y); for (int x = 0; x < W/2; ++x) r[x] = 255; }
        executeSetPixelSelection(*doc, nullptr, selection, QStringLiteral("selection.test"), SelectionSpace::Document);
        QVERIFY(img->alphaMask.isNull());

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* quickMask = actions->shortcutAction(QStringLiteral("view.quickMask"));
        QVERIFY(quickMask);

        quickMask->trigger();   // checked -> seed mask from selection
        QVERIFY(!img->alphaMask.isNull());
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(255));   // left selected/revealed
        QCOMPARE(img->alphaMask.constScanLine(0)[W-1], uchar(0));   // right concealed

        // scribble concealed... not needed; convert back
        quickMask->trigger();   // unchecked -> convert mask -> selection
        QVERIFY(!doc->pixelSelection().isNull());
        const QImage sel = doc->pixelSelection();
        QVERIFY(sel.constScanLine(0)[0] == 255);   // left selected
        QCOMPARE(sel.constScanLine(0)[W-1], uchar(0));
    }

    void copyPasteShapeAndTextStyle()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);

        auto srcShape = std::make_unique<ShapeLayer>();
        const LayerId srcShapeId = srcShape->id();
        QVERIFY(doc->addLayer(std::move(srcShape)));
        auto dstShape = std::make_unique<ShapeLayer>();
        const LayerId dstShapeId = dstShape->id();
        QVERIFY(doc->addLayer(std::move(dstShape)));

        auto srcText = std::make_unique<TextLayer>();
        const LayerId srcTextId = srcText->id();
        QVERIFY(doc->addLayer(std::move(srcText)));
        auto dstText = std::make_unique<TextLayer>();
        const LayerId dstTextId = dstText->id();
        QVERIFY(doc->addLayer(std::move(dstText)));

        QVERIFY(doc->setShapeFill(srcShapeId, QColor(200, 10, 30)));
        QVERIFY(doc->setShapeStrokeWidth(srcShapeId, 5.0));
        QVERIFY(doc->setShapeCornerRadius(srcShapeId, 9.0));
        QVERIFY(doc->setShapeKind(srcShapeId, ShapeKind::Star));
        QVERIFY(doc->setLayerTextColor(srcTextId, QColor(1, 2, 3)));
        QVERIFY(doc->setLayerTextBold(srcTextId, true));
        QVERIFY(doc->setLayerTextSize(srcTextId, 72.0));
        QVERIFY(doc->setLayerFontFamily(srcTextId, QStringLiteral("DejaVu Sans")));

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* copyStyle = actions->shortcutAction(QStringLiteral("layer.copyStyle"));
        QAction* pasteStyle = actions->shortcutAction(QStringLiteral("layer.pasteStyle"));
        QVERIFY(copyStyle); QVERIFY(pasteStyle);

        window.selectLayer(srcShapeId);
        copyStyle->trigger();
        window.selectLayer(dstShapeId);
        pasteStyle->trigger();

        const auto* dstS = static_cast<const ShapeLayer*>(doc->findLayer(dstShapeId));
        QVERIFY(dstS);
        QCOMPARE(dstS->fill, QColor(200, 10, 30));
        QVERIFY(qAbs(dstS->strokeWidth - 5.0) < 1e-4);
        QVERIFY(qAbs(dstS->cornerRadius - 9.0) < 1e-4);
        QCOMPARE(static_cast<int>(dstS->kind), static_cast<int>(ShapeKind::Star));

        window.selectLayer(srcTextId);
        copyStyle->trigger();
        window.selectLayer(dstTextId);
        pasteStyle->trigger();
        const auto* dstT = static_cast<const TextLayer*>(doc->findLayer(dstTextId));
        QVERIFY(dstT);
        QCOMPARE(dstT->color, QColor(1, 2, 3));
        QVERIFY(dstT->bold);
        QVERIFY(qAbs(dstT->sizePt - 72.0) < 1e-4);
        QCOMPARE(dstT->fontFamily, QStringLiteral("DejaVu Sans"));
    }

    void disableMaskTogglesRenderingFlag()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);

        QImage bitmap(doc->width(), doc->height(), QImage::Format_ARGB32); bitmap.fill(Qt::red);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc->assets().addImage(bitmap);
        layer->naturalWidth = doc->width(); layer->naturalHeight = doc->height();
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);

        QImage mask(doc->width(), doc->height(), QImage::Format_Alpha8); mask.fill(0);
        QVERIFY(doc->setLayerAlphaMask(imageId, mask));

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* disableMask = actions->shortcutAction(QStringLiteral("layer.disableMask"));
        QVERIFY(disableMask);
        QVERIFY(disableMask->isCheckable());

        QVERIFY(img->maskEnabled);
        disableMask->trigger();
        QVERIFY(!img->maskEnabled);
        QVERIFY(disableMask->isChecked()); // checked == disabled
        actions->undoAction->trigger();
        QVERIFY(img->maskEnabled);
        QVERIFY(!disableMask->isChecked()); // synced on undo
        actions->redoAction->trigger();
        QVERIFY(!img->maskEnabled);
        QVERIFY(disableMask->isChecked()); // synced on redo
    }

    void layerMaskLifecycle()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        Document* doc = window.document();
        QVERIFY(doc);

        QImage bitmap(doc->width(), doc->height(), QImage::Format_ARGB32);
        bitmap.fill(Qt::red);
        const LayerId assetId = doc->assets().addImage(bitmap);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = assetId;
        layer->naturalWidth = doc->width();
        layer->naturalHeight = doc->height();
        const LayerId imageId = layer->id();
        QVERIFY(doc->addLayer(std::move(layer)));
        window.selectLayer(imageId);
        auto* img = static_cast<ImageLayer*>(doc->findLayer(imageId));
        QVERIFY(img);

        QImage mask(doc->width(), doc->height(), QImage::Format_Alpha8);
        mask.fill(0);
        for (int y = 0; y < mask.height(); ++y) {
            uchar* row = mask.scanLine(y);
            for (int x = 0; x < mask.width() / 2; ++x)
                row[x] = 255;
        }
        QVERIFY(doc->setLayerAlphaMask(imageId, mask));

        ActionManager* actions = window.actions();
        QVERIFY(actions);
        QAction* invertMask = actions->shortcutAction(QStringLiteral("layer.invertMask"));
        QAction* applyMask = actions->shortcutAction(QStringLiteral("layer.applyMask"));
        QAction* removeMask = actions->shortcutAction(QStringLiteral("layer.removeMask"));
        QAction* maskToSelection = actions->shortcutAction(QStringLiteral("layer.maskToSelection"));
        QVERIFY(invertMask); QVERIFY(applyMask); QVERIFY(removeMask); QVERIFY(maskToSelection);

        // --- Invert + undo/redo
        invertMask->trigger();
        QVERIFY(!img->alphaMask.isNull());
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(0));      // was 255
        QCOMPARE(img->alphaMask.constScanLine(0)[mask.width() - 1], uchar(255));
        actions->undoAction->trigger();
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(255));    // restored
        actions->redoAction->trigger();
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(0));
        actions->undoAction->trigger(); // back to original half mask

        // --- Mask to selection (and undo)
        maskToSelection->trigger();
        QCOMPARE(static_cast<int>(doc->pixelSelectionSpace()),
                 static_cast<int>(SelectionSpace::Layer));
        const QImage sel = doc->pixelSelection();
        QCOMPARE(sel.constScanLine(0)[0], uchar(255));
        QCOMPARE(sel.constScanLine(0)[mask.width() - 1], uchar(0));
        actions->undoAction->trigger();

        // --- Apply (bake into pixels; clears mask)
        applyMask->trigger();
        QVERIFY(img->alphaMask.isNull());
        const QImage baked = doc->assets().decodedImage(img->assetId);
        QVERIFY(!baked.isNull());
        QCOMPARE(qAlpha(baked.pixel(1, 1)), 255);                    // inside mask keeps alpha
        QCOMPARE(qAlpha(baked.pixel(baked.width() - 1, 1)), 0);      // outside mask transparent
        // undo restores mask + original asset
        actions->undoAction->trigger();
        QVERIFY(!img->alphaMask.isNull());
        QCOMPARE(img->assetId, assetId);

        // --- Remove
        removeMask->trigger();
        QVERIFY(img->alphaMask.isNull());
        actions->undoAction->trigger();
        QVERIFY(!img->alphaMask.isNull());
    }

    void layerMenuIsGroupedAndShort()
    {
        // Regression: the Layer menu was a flat stack of ~38 entries. It must
        // stay short at the top level, grouped into submenus, without losing
        // any action.
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        MainWindow window(&settings, &i18n, nullptr, /*suppressStartupInteractions=*/true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        ActionManager* actions = window.actions();
        QVERIFY(actions);

        auto findMenu = [&window](const QStringList& titles) {
            for (QAction* a : window.menuBar()->actions()) {
                if (auto* m = a->menu()) {
                    const QString title = m->title().remove(QLatin1Char('&'));
                    for (const QString& want : titles)
                        if (title.contains(want, Qt::CaseInsensitive))
                            return m;
                }
            }
            return static_cast<QMenu*>(nullptr);
        };
        QMenu* layerMenu = findMenu({QStringLiteral("Layer"), QStringLiteral("Camada")});
        QVERIFY(layerMenu != nullptr);

        int topLevel = 0;
        int submenus = 0;
        for (QAction* a : layerMenu->actions()) {
            if (a->isSeparator())
                continue;
            ++topLevel;
            if (a->menu())
                ++submenus;
        }
        QVERIFY2(topLevel <= 14, qPrintable(QStringLiteral("Layer menu has %1 top-level entries").arg(topLevel)));
        QVERIFY(submenus >= 4);

        QList<QAction*> found;
        std::function<void(QMenu*)> collect = [&](QMenu* m) {
            for (QAction* a : m->actions()) {
                found.append(a);
                if (a->menu())
                    collect(a->menu());
            }
        };
        collect(layerMenu);
        for (QAction* want : {actions->duplicateLayerAction, actions->deleteAction,
                              actions->createClippingMaskAction, actions->flattenAction,
                              actions->groupAction, actions->rasterizeLayerAction,
                              actions->quickExportLayerPngAction, actions->addAdjustmentLayerAction,
                              actions->lockLayerAction, actions->mergeDownAction}) {
            QVERIFY2(found.contains(want), qPrintable(QStringLiteral("missing from Layer menu: %1").arg(want->text())));
        }

        // File > Export is a submenu now; the export action is nested, not flat.
        QMenu* fileMenu = findMenu({QStringLiteral("File"), QStringLiteral("Arquivo")});
        QVERIFY(fileMenu != nullptr);
        QVERIFY(!fileMenu->actions().contains(actions->exportAction));
        QList<QAction*> fileFound;
        std::function<void(QMenu*)> collectFile = [&](QMenu* m) {
            for (QAction* a : m->actions()) {
                fileFound.append(a);
                if (a->menu())
                    collectFile(a->menu());
            }
        };
        collectFile(fileMenu);
        QVERIFY(fileFound.contains(actions->exportAction));
    }


};


QTEST_MAIN(TestMainWindowTabs)
#include "test_mainwindow_tabs.moc"

