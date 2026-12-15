#include <QtTest>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QSettings>

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "ui/navigatorpanel.h"
#include "ui/swatchpanel.h"
#include "ui/tooloptionsbar.h"
#include "ui/actionmanager.h"
#include "ui/frameinspector.h"
#include <QComboBox>
#include <QLabel>
#include <QDoubleSpinBox>
#include "services/settingsservice.h"
#include "localization/i18nservice.h"

using namespace cc;

class TestPanels final : public QObject
{
    Q_OBJECT

private slots:
    void navigatorBuildsInitialThumbnail();
    void navigatorRebuildsWhenDocumentChanges();
    void swatchesFollowToolOptionsColor();
    void toolOptionsEmitsColorChange();
    void contextPanelSuggestsActionsForState();
    void contextFrequencyPersistsAcrossSessions();
    void variantActionsAreRegisteredAndExclusive();
    void frameInspectorSyncsWithLayer();
    void optionsScrollRangeFollowsCurrentPage();
    void toolReadoutAndBackgroundContext();
};

static Document* makeRedDocument()
{
    auto* doc = new Document(100, 60);
    auto background = std::make_unique<BackgroundLayer>();
    background->fill = QColor(210, 20, 30);
    doc->addLayer(std::move(background));
    return doc;
}

static bool containsReddishPixel(const QImage& image)
{
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.red() > 150 && c.green() < 100 && c.blue() < 100)
                return true;
        }
    return false;
}

void TestPanels::navigatorBuildsInitialThumbnail()
{
    std::unique_ptr<Document> doc(makeRedDocument());
    NavigatorPanel panel;
    panel.resize(240, 160);
    panel.setDocument(doc.get());
    const QImage frame = panel.grab().toImage();
    QVERIFY2(containsReddishPixel(frame),
             "Navigator não construiu a miniatura no primeiro paint");
}

void TestPanels::navigatorRebuildsWhenDocumentChanges()
{
    std::unique_ptr<Document> doc(makeRedDocument());
    NavigatorPanel panel;
    panel.resize(240, 160);
    panel.setDocument(doc.get());
    QVERIFY(containsReddishPixel(panel.grab().toImage()));

    auto* background = static_cast<BackgroundLayer*>(doc->rootGroup()->children.front().get());
    background->fill = QColor(20, 180, 40);
    doc->touchLayer(background->id());
    QCoreApplication::processEvents();
    const QImage frame = panel.grab().toImage();
    bool green = false;
    for (int y = 0; y < frame.height() && !green; ++y)
        for (int x = 0; x < frame.width(); ++x) {
            const QColor c = frame.pixelColor(x, y);
            if (c.green() > 140 && c.red() < 100) {
                green = true;
                break;
            }
        }
    QVERIFY(green);
}

void TestPanels::swatchesFollowToolOptionsColor()
{
    ToolOptionsBar options;
    SwatchPanel swatches;
    connect(&options, &ToolOptionsBar::paintColorChanged,
            &swatches, &SwatchPanel::setCurrentColor);

    const QColor color(18, 52, 86);
    options.setPaintColor(color);
    QCOMPARE(swatches.currentColor(), color);
    // A integração usa exatamente este signal; valida que o destino existe e
    // que a cor foi emitida sem loops.
    QSignalSpy spy(&options, &ToolOptionsBar::paintColorChanged);
    options.setPaintColor(QColor(90, 40, 10));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(swatches.currentColor(), QColor(90, 40, 10));
}

void TestPanels::toolOptionsEmitsColorChange()
{
    ToolOptionsBar options;
    QSignalSpy spy(&options, &ToolOptionsBar::paintColorChanged);
    const QColor color(1, 2, 3);
    options.setPaintColor(color);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).value<QColor>(), color);
}

void TestPanels::contextPanelSuggestsActionsForState()
{
    // Smart context: suggestions follow document/layer/selection state, and
    // clicking one emits contextActionRequested for MainWindow to handle.
    ToolOptionsBar options;
    QSignalSpy spy(&options, &ToolOptionsBar::contextActionRequested);
    QVERIFY(spy.isValid());

    auto buttonsByObjectName = [&options](const QString& name) {
        return options.findChildren<QPushButton*>(name);
    };

    // Empty document -> start-here actions.
    ToolOptionsBar::ContextState empty;
    empty.hasDocument = true;
    empty.hasLayers = false;
    options.refreshContextActions(empty);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_importImage")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_selectSubject")).size(), 0);

    // Image layer + pixel selection -> subject/selection actions.
    ToolOptionsBar::ContextState imageSel;
    imageSel.hasDocument = true;
    imageSel.hasLayers = true;
    imageSel.layerKind = 1;
    imageSel.hasPixelSelection = true;
    options.refreshContextActions(imageSel);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_selectSubject")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_copySelection")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_maskFromSelection")).size(), 1);

    // Clicking a suggestion emits its id.
    auto* btn = buttonsByObjectName(QStringLiteral("ContextAction_copySelection")).first();
    btn->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("copySelection"));

    // Text layer (no pixel selection) -> edit text, no selection actions.
    ToolOptionsBar::ContextState text;
    text.hasDocument = true;
    text.hasLayers = true;
    text.layerKind = 2;
    options.refreshContextActions(text);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_editText")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_copySelection")).size(), 0);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_selectSubject")).size(), 0);

    // Multi-selection + locked + text-behind-ready -> those actions appear.
    ToolOptionsBar::ContextState multi = imageSel;
    multi.hasPixelSelection = false;
    multi.hasMultipleLayers = true;
    multi.textBehindReady = true;
    multi.layerLocked = true;
    options.refreshContextActions(multi);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_groupLayers")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_mergeSelected")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_textBehindSubject")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_unlockLayer")).size(), 1);
    QCOMPARE(buttonsByObjectName(QStringLiteral("ContextAction_quickRemoveBg")).size(), 1);

    // Frequency ordering: using "addText" twice moves it ahead of "importImage".
    auto creationOrder = [&options]() {
        QStringList names;
        for (QPushButton* b : options.findChildren<QPushButton*>()) {
            if (b->objectName().startsWith(QStringLiteral("ContextAction_")))
                names.append(b->objectName());
        }
        return names;
    };
    options.refreshContextActions(empty);
    auto* addTextBtn = buttonsByObjectName(QStringLiteral("ContextAction_addText")).first();
    addTextBtn->click();
    addTextBtn->click();
    options.refreshContextActions(empty);
    const QStringList order = creationOrder();
    QVERIFY2(order.indexOf(QStringLiteral("ContextAction_addText"))
                 < order.indexOf(QStringLiteral("ContextAction_importImage")),
             qPrintable(order.join(QStringLiteral(","))));
}

void TestPanels::contextFrequencyPersistsAcrossSessions()
{
    // Clicking a suggestion persists its count; a fresh ToolOptionsBar with
    // the same settings file restores the ordering.
    const QString settingsPath = QDir::temp().filePath(
        QStringLiteral("creatorcanvas-context-test-%1.ini").arg(QRandomGenerator::global()->generate()));
    QFile::remove(settingsPath);
    auto orderOf = [](ToolOptionsBar& options) {
        QStringList names;
        for (QPushButton* b : options.findChildren<QPushButton*>()) {
            if (b->objectName().startsWith(QStringLiteral("ContextAction_")))
                names.append(b->objectName());
        }
        return names;
    };
    ToolOptionsBar::ContextState empty;
    empty.hasDocument = true;
    empty.hasLayers = false;
    {
        SettingsService settings(settingsPath);
        ToolOptionsBar options;
        options.setSettings(&settings);
        options.refreshContextActions(empty);
        options.findChild<QPushButton*>(QStringLiteral("ContextAction_addText"))->click();
        options.findChild<QPushButton*>(QStringLiteral("ContextAction_addText"))->click();
    } // destructors flush QSettings
    {
        SettingsService settings(settingsPath);
        ToolOptionsBar options;
        options.setSettings(&settings);
        options.refreshContextActions(empty);
        const QStringList order = orderOf(options);
        QVERIFY2(order.indexOf(QStringLiteral("ContextAction_addText"))
                     < order.indexOf(QStringLiteral("ContextAction_importImage")),
                 qPrintable(order.join(QStringLiteral(","))));
    }
    QFile::remove(settingsPath);
}

void TestPanels::variantActionsAreRegisteredAndExclusive()
{
    // Brush types / retouch modes exist as palette-searchable checkable
    // actions in exclusive groups (first checked by default).
    QTemporaryDir tmpDir;
    SettingsService settings(tmpDir.path() + "/settings.json");
    I18nService i18n(&settings, {":/locales"});
    QVERIFY(i18n.loadAvailableLanguages());
    ActionManager actions;
    actions.createActions(&i18n);
    QCOMPARE(actions.paintBrushActions.size(), 10); // Brush..Eraser + Scatter/Texture/ColorReplacement/Pattern/Mixer
    QCOMPARE(actions.retouchModeActions.size(), 6);
    QVERIFY(actions.paintBrushActions.at(0)->isChecked());
    QVERIFY(actions.retouchModeActions.at(0)->isChecked());
    actions.paintBrushActions.at(4)->setChecked(true);
    QVERIFY(!actions.paintBrushActions.at(0)->isChecked());
    QVERIFY(actions.paintBrushActions.at(4)->isChecked());
    QCOMPARE(actions.actionId(actions.paintBrushActions.at(4)), QStringLiteral("tool.paint.eraser"));
    QCOMPARE(actions.actionId(actions.retouchModeActions.at(5)), QStringLiteral("tool.retouch.sponge"));
}

void TestPanels::optionsScrollRangeFollowsCurrentPage()
{
    // Regression: the stacked options pages made the scroll area's range
    // follow the WIDEST page (Paint, ~1200 px) even on narrow pages like
    // Select - a long phantom scrollbar with empty space to the right.
    ToolOptionsBar options;
    options.resize(900, 160);
    options.show();
    QVERIFY(QTest::qWaitForWindowExposed(&options));
    auto* scroll = options.findChild<QScrollArea*>(QStringLiteral("ToolOptionsScrollArea"));
    QVERIFY(scroll != nullptr);

    options.setCurrentTool(CanvasTool::Select);
    QCoreApplication::processEvents();
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);

    // The Paint page (Brush defaults, conditional controls hidden after
    // critique F1/F13) now fits 900 px: no scroll range needed.
    options.setCurrentTool(CanvasTool::Paint);
    QCoreApplication::processEvents();
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);

    // Back to Select: phantom range must disappear again.
    options.setCurrentTool(CanvasTool::Select);
    QCoreApplication::processEvents();
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
}

void TestPanels::toolReadoutAndBackgroundContext()
{
    // F2: the context row names the active tool. F5: with only the
    // Background as base and nothing selected, the context title says so
    // instead of the misleading "No layer selected".
    ToolOptionsBar options;
    options.show();
    QVERIFY(QTest::qWaitForWindowExposed(&options));
    auto* readout = options.findChild<QLabel*>(QStringLiteral("ToolNameReadout"));
    QVERIFY(readout != nullptr);

    options.setCurrentTool(CanvasTool::Paint);
    QCOMPARE(readout->text(), QStringLiteral("Paint"));
    options.setCurrentTool(CanvasTool::Marquee);
    QCOMPARE(readout->text(), QStringLiteral("Marquee"));

    ToolOptionsBar::ContextState state;
    state.hasDocument = true;
    state.hasLayers = true;
    state.layerKind = 0;
    state.hasBackground = true;
    options.refreshContextActions(state);
    bool foundBackgroundTitle = false;
    for (QLabel* lbl : options.findChildren<QLabel*>()) {
        if (lbl->text().contains(QStringLiteral("Background is the base layer")))
            foundBackgroundTitle = true;
    }
    QVERIFY(foundBackgroundTitle);
}

void TestPanels::frameInspectorSyncsWithLayer()
{
    // Selecting a frame layer populates the dedicated inspector; changing
    // the fit combo writes back to the layer.
    QTemporaryDir tmpDir;
    SettingsService settings(tmpDir.path() + "/settings.json");
    I18nService i18n(&settings, {":/locales"});
    QVERIFY(i18n.loadAvailableLanguages());
    Document doc(100, 80);
    auto frame = std::make_unique<FrameLayer>();
    frame->frameRect = QRectF(0, 0, 40, 30);
    frame->fitMode = 1;
    const LayerId frameId = frame->id();
    QVERIFY(doc.addLayer(std::move(frame)));

    FrameInspector inspector(&i18n, &doc, nullptr);
    inspector.setSelectedLayer(frameId);
    auto* fitCombo = inspector.findChild<QComboBox*>();
    QVERIFY(fitCombo != nullptr);
    QCOMPARE(fitCombo->currentIndex(), 1); // Contain
    auto* widthSpin = inspector.findChild<QDoubleSpinBox*>(QStringLiteral("FrameWidthSpin"));
    // (objectName may be unset; fall back to first spinbox in the inspector)
    if (!widthSpin)
        widthSpin = inspector.findChild<QDoubleSpinBox*>();
    QVERIFY(widthSpin != nullptr);
    QCOMPARE(widthSpin->value(), 40.0);

    fitCombo->setCurrentIndex(2); // Stretch
    const auto* layer = static_cast<const FrameLayer*>(doc.findLayer(frameId));
    QCOMPARE(layer->fitMode, 2);
}

QTEST_MAIN(TestPanels)
#include "test_panels.moc"
