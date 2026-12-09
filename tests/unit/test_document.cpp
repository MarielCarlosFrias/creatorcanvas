#include "core/Document.h"
#include "core/DocumentController.h"
#include "core/serialization/ProjectFile.h"

#include <QSignalSpy>
#include <QtTest>

using namespace cc;

namespace {

std::unique_ptr<TextLayer> makeText(const QString& name)
{
    auto layer = std::make_unique<TextLayer>();
    layer->name = name;
    return layer;
}

std::unique_ptr<GroupLayer> makeGroup(const QString& name)
{
    auto layer = std::make_unique<GroupLayer>();
    layer->name = name;
    return layer;
}

std::unique_ptr<ShapeLayer> makeShape(const QString& name, ShapeKind kind = ShapeKind::Rectangle)
{
    auto layer = std::make_unique<ShapeLayer>();
    layer->name = name;
    layer->kind = kind;
    return layer;
}

class RecordingDocumentObserver final : public IDocumentObserver
{
public:
    void onDocumentChanged(Document* document) override
    {
        documentChangedCount++;
        lastDocument = document;
    }

    int documentChangedCount = 0;
    Document* lastDocument = nullptr;
};

} // namespace

class TestDocument final : public QObject
{
    Q_OBJECT

private slots:
    void documentVersionRestoresPixelSelection()
    {
        Document document(32, 24);
        QImage selection(32, 24, QImage::Format_Alpha8);
        selection.fill(0);
        selection.bits()[5 * selection.bytesPerLine() + 4] = 255;
        document.setPixelSelection(selection);
        QCOMPARE(document.pixelSelection().constScanLine(5)[4], uchar(255));

        const QUuid version = document.createDocumentVersion(QStringLiteral("selection"));
        document.clearPixelSelection();
        QVERIFY(document.pixelSelection().isNull());

        QVERIFY(document.restoreDocumentVersion(version));
        QCOMPARE(document.pixelSelection().format(), QImage::Format_Alpha8);
        QCOMPARE(document.pixelSelection().constScanLine(5)[4], uchar(255));
    }

    void documentControllerRebindsAllObservers()
    {
        DocumentController controller;
        RecordingDocumentObserver canvas;
        RecordingDocumentObserver layers;
        RecordingDocumentObserver inspector;

        controller.registerObserver(&canvas);
        controller.registerObserver(&layers);
        controller.registerObserver(&inspector);
        QCOMPARE(canvas.documentChangedCount, 1);
        QVERIFY(canvas.lastDocument == nullptr);

        auto first = std::make_unique<Document>(100, 100);
        controller.setDocument(std::move(first));
        Document* firstDocument = controller.currentDocument();
        QVERIFY(firstDocument != nullptr);
        QVERIFY(canvas.lastDocument == firstDocument);
        QVERIFY(layers.lastDocument == firstDocument);
        QVERIFY(inspector.lastDocument == firstDocument);

        auto recovered = std::make_unique<Document>(200, 150);
        controller.setDocument(std::move(recovered));
        Document* recoveredDocument = controller.currentDocument();
        QVERIFY(recoveredDocument != nullptr);
        QCOMPARE(recoveredDocument->width(), 200);
        QVERIFY(canvas.lastDocument == recoveredDocument);
        QVERIFY(layers.lastDocument == recoveredDocument);
        QVERIFY(inspector.lastDocument == recoveredDocument);
        QCOMPARE(canvas.documentChangedCount, 3);
        QCOMPARE(layers.documentChangedCount, 3);
        QCOMPARE(inspector.documentChangedCount, 3);
    }

    void constructorCreatesRootGroup()
    {
        Document doc(1280, 720, 96);
        QVERIFY(doc.rootGroup() != nullptr);
        QCOMPARE(doc.rootGroup()->type(), LayerType::Group);
        QCOMPARE(doc.width(), 1280);
        QCOMPARE(doc.height(), 720);
        QCOMPARE(doc.dpi(), 96);
        QVERIFY(!doc.rootGroup()->id().isNull());

        const LayerId rootId = doc.rootGroup()->id();
        QVERIFY(doc.findLayer(rootId) == doc.rootGroup());
        QVERIFY(doc.parentOf(rootId) == nullptr);
        QCOMPARE(doc.indexOf(rootId), -1);
    }

    void addAppendsToTopByDefault()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        Layer* pa = a.get();
        Layer* pb = b.get();

        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));

        QVERIFY(doc.findLayer(pa->id()) == pa);
        QVERIFY(doc.parentOf(pa->id()) == doc.rootGroup());
        QCOMPARE(doc.indexOf(pa->id()), 0);
        QCOMPARE(doc.indexOf(pb->id()), 1);
    }

    void clippingRequiresVisibleBaseLayer()
    {
        Document doc(100, 100);
        auto top = makeText("Top");
        const LayerId topId = top->id();
        QVERIFY(doc.addLayer(std::move(top)));

        // Sem camada abaixo, o recorte é recusado.
        QVERIFY(!doc.setLayerClipped(topId, true));
        QVERIFY(!doc.findLayer(topId)->clipped);

        // Com uma base visível abaixo, o recorte é aceito.
        auto base = makeText("Base");
        const LayerId baseId = base->id();
        QVERIFY(doc.addLayer(std::move(base), nullptr, 0));
        QVERIFY(doc.setLayerClipped(topId, true));
        QVERIFY(doc.findLayer(topId)->clipped);

        // Base oculta: o recorte deixa de ter efeito — liberar é recusado
        // enquanto não houver base visível, mas o estado é preservado.
        QVERIFY(doc.setLayerVisible(baseId, false));
        QVERIFY(doc.findLayer(topId)->clipped);
    }

    void adjustmentLayerCannotBeClipped()
    {
        Document doc(100, 100);
        auto base = makeText("Base");
        auto adj = std::make_unique<AdjustmentLayer>();
        const LayerId adjId = adj->id();
        QVERIFY(doc.addLayer(std::move(base)));
        QVERIFY(doc.addLayer(std::move(adj)));

        // Camada de ajuste não é recortada isolada (o ajuste já atua sobre
        // o acumulado).
        QVERIFY(!doc.setLayerClipped(adjId, true));
        QVERIFY(!doc.findLayer(adjId)->clipped);
    }

    void addAtBottomIndex()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        const LayerId ia = a->id();
        const LayerId ib = b->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));

        auto c = makeText("C");
        const LayerId ic = c->id();
        QVERIFY(doc.addLayer(std::move(c), nullptr, 0));

        QCOMPARE(doc.indexOf(ic), 0);
        QCOMPARE(doc.indexOf(ia), 1);
        QCOMPARE(doc.indexOf(ib), 2);
    }

    void addRejectsNullLayer()
    {
        Document doc(100, 100);
        QVERIFY(!doc.addLayer(nullptr));
    }

    void addRejectsParentOutsideTree()
    {
        Document doc(100, 100);
        auto foreign = makeGroup("foreign");
        QVERIFY(!doc.addLayer(makeText("x"), foreign.get()));
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(0));
    }

    void takeLayerRemovesAndReturnsOwnership()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        const LayerId ib = b->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));

        auto taken = doc.takeLayer(ib);
        QVERIFY(taken != nullptr);
        QCOMPARE(taken->id(), ib);
        QVERIFY(doc.findLayer(ib) == nullptr);
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(1));

        QVERIFY(doc.takeLayer(ib) == nullptr);                    // already gone
        QVERIFY(doc.takeLayer(doc.rootGroup()->id()) == nullptr); // root protected
    }

    void removeLayerDeletes()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        const LayerId id = a->id();
        QVERIFY(doc.addLayer(std::move(a)));

        QVERIFY(doc.removeLayer(id));
        QVERIFY(doc.findLayer(id) == nullptr);
        QVERIFY(!doc.removeLayer(id));
        QVERIFY(!doc.removeLayer(newLayerId()));
    }

    void reorderWithinParent()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        auto c = makeText("C");
        const LayerId ia = a->id(), ib = b->id(), ic = c->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));
        QVERIFY(doc.addLayer(std::move(c)));

        QVERIFY(doc.reorderLayer(ic, nullptr, 0)); // C to bottom
        QCOMPARE(doc.indexOf(ic), 0);
        QCOMPARE(doc.indexOf(ia), 1);
        QCOMPARE(doc.indexOf(ib), 2);
    }

    void reorderUsesFinalIndexSemantics()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        auto c = makeText("C");
        const LayerId ia = a->id(), ib = b->id(), ic = c->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));
        QVERIFY(doc.addLayer(std::move(c)));

        // Move A (index 0) to index 2 -> [B, C, A]
        QVERIFY(doc.reorderLayer(ia, nullptr, 2));
        QCOMPARE(doc.indexOf(ib), 0);
        QCOMPARE(doc.indexOf(ic), 1);
        QCOMPARE(doc.indexOf(ia), 2);
    }

    void reorderAcrossParents()
    {
        Document doc(100, 100);
        auto group = makeGroup("G");
        GroupLayer* groupPtr = group.get();
        QVERIFY(doc.addLayer(std::move(group)));

        auto text = makeText("T");
        const LayerId it = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        QVERIFY(doc.reorderLayer(it, groupPtr, -1));
        QVERIFY(doc.parentOf(it) == groupPtr);
        QCOMPARE(doc.indexOf(it), 0);
        QCOMPARE(groupPtr->children.size(), std::size_t(1));
    }

    void reorderRejectsCycles()
    {
        Document doc(100, 100);
        auto group = makeGroup("G");
        GroupLayer* groupPtr = group.get();
        QVERIFY(doc.addLayer(std::move(group)));

        auto sub = makeGroup("S");
        GroupLayer* subPtr = sub.get();
        QVERIFY(doc.addLayer(std::move(sub), groupPtr));

        // A group cannot be moved into its own subtree...
        QVERIFY(!doc.reorderLayer(groupPtr->id(), subPtr, 0));
        // ...nor into itself.
        QVERIFY(!doc.reorderLayer(subPtr->id(), subPtr, 0));
        // Unknown layers and the root are rejected too.
        QVERIFY(!doc.reorderLayer(newLayerId(), nullptr, 0));
        QVERIFY(!doc.reorderLayer(doc.rootGroup()->id(), nullptr, 0));

        // Tree untouched.
        QCOMPARE(doc.indexOf(groupPtr->id()), 0);
        QCOMPARE(doc.indexOf(subPtr->id()), 0);
    }

    void duplicateTextLayer()
    {
        Document doc(100, 100);
        auto text = makeText("Title");
        text->content = QStringLiteral("Hello");
        text->sizePt = 64.0;
        const LayerId originalId = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        const LayerId copyId = doc.duplicateLayer(originalId);
        QVERIFY(!copyId.isNull());
        QVERIFY(copyId != originalId);

        auto* copy = static_cast<TextLayer*>(doc.findLayer(copyId));
        QVERIFY(copy != nullptr);
        QCOMPARE(copy->name, QStringLiteral("Title copy"));
        QCOMPARE(copy->content, QStringLiteral("Hello"));
        QCOMPARE(copy->sizePt, 64.0);
        QVERIFY(doc.parentOf(copyId) == doc.parentOf(originalId));
        QCOMPARE(doc.indexOf(copyId), doc.indexOf(originalId) + 1);

        // Original untouched, still below the copy.
        auto* original = static_cast<TextLayer*>(doc.findLayer(originalId));
        QVERIFY(original != nullptr);
        QCOMPARE(original->name, QStringLiteral("Title"));
        QCOMPARE(doc.indexOf(originalId), 0);
    }

    void duplicateGroupDeepWithFreshIds()
    {
        Document doc(100, 100);
        auto group = makeGroup("Chars");
        GroupLayer* groupPtr = group.get();

        auto c1 = makeText("C1");
        auto c2 = makeText("C2");
        const LayerId c1Id = c1->id();
        const LayerId c2Id = c2->id();
        group->children.push_back(std::move(c1));
        group->children.push_back(std::move(c2));
        QVERIFY(doc.addLayer(std::move(group)));

        const LayerId copyId = doc.duplicateLayer(groupPtr->id());
        QVERIFY(!copyId.isNull());
        auto* copyGroup = static_cast<GroupLayer*>(doc.findLayer(copyId));
        QVERIFY(copyGroup != nullptr);
        QCOMPARE(copyGroup->children.size(), std::size_t(2));

        // Every copied node has a fresh id.
        QVERIFY(copyGroup->id() != groupPtr->id());
        QVERIFY(copyGroup->children[0]->id() != c1Id);
        QVERIFY(copyGroup->children[1]->id() != c2Id);
        // Child names preserved (suffix only on the duplicated top level).
        QCOMPARE(copyGroup->children[0]->name, QStringLiteral("C1"));
        QCOMPARE(copyGroup->children[1]->name, QStringLiteral("C2"));
    }

    void duplicateRejectsRootAndUnknown()
    {
        Document doc(100, 100);
        QVERIFY(doc.duplicateLayer(doc.rootGroup()->id()).isNull());
        QVERIFY(doc.duplicateLayer(newLayerId()).isNull());
    }

    void propertySettersEmitOnceOnChange()
    {
        Document doc(100, 100);
        auto text = makeText("T");
        const LayerId id = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        QSignalSpy spy(&doc, &Document::layerPropertyChanged);
        QVERIFY(spy.isValid());

        // Limpa qualquer sinal que possa ter vindo do addLayer (embora não devesse)
        spy.clear();

        // 1. Visible: deve emitir
        QVERIFY(doc.setLayerVisible(id, false));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().first().value<QUuid>(), id);

        // 2. Visible novamente (sem mudança): não deve emitir
        QVERIFY(doc.setLayerVisible(id, false));
        QCOMPARE(spy.count(), 1);

        // 3. Opacity: de 1.0 para 0.5 -> deve emitir
        QVERIFY(doc.setLayerOpacity(id, 0.5f));
        QCOMPARE(spy.count(), 2);
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(id))->opacity(), 0.5f);

        // 4. Opacity de volta para 1.0 (sem mudança porque já estava? Não, estava 0.5, então muda)
        // Na verdade, isso vai emitir porque 0.5 != 1.0. O teste original esperava que não emitisse,
        // mas aqui vamos apenas garantir que a contagem aumente se houver mudança.
        // Para manter a coerência, vou usar um valor que já está definido, como 0.5 novamente.
        // Mas vamos testar com o mesmo valor para não emitir.
        QVERIFY(doc.setLayerOpacity(id, 0.5f)); // mesmo valor -> sem mudança
        QCOMPARE(spy.count(), 2);

        // 5. Name: deve emitir
        QVERIFY(doc.setLayerName(id, QStringLiteral("Renamed")));
        QCOMPARE(spy.count(), 3);

        // 6. Locked: deve emitir
        QVERIFY(doc.setLayerLocked(id, true));
        QCOMPARE(spy.count(), 4);

        // Bloqueado: setLayerBlendMode não deve alterar nem emitir
        QVERIFY(!doc.setLayerBlendMode(id, BlendMode::Multiply));
        QCOMPARE(spy.count(), 4);

        // Desbloquear: deve emitir
        QVERIFY(doc.setLayerLocked(id, false));
        QCOMPARE(spy.count(), 5);

        // 7. BlendMode: agora que está desbloqueado, deve emitir
        QVERIFY(doc.setLayerBlendMode(id, BlendMode::Multiply));
        QCOMPARE(spy.count(), 6);

        // Unknown ids: não devem emitir
        QVERIFY(!doc.setLayerVisible(newLayerId(), true));
        QVERIFY(!doc.setLayerName(newLayerId(), QStringLiteral("x")));
        QCOMPARE(spy.count(), 6);
    }

    void structureChangedSignalPerOperation()
    {
        Document doc(100, 100);
        QSignalSpy spy(&doc, &Document::structureChanged);
        QVERIFY(spy.isValid());

        auto a = makeText("A");
        const LayerId ia = a->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QCOMPARE(spy.count(), 1);

        QVERIFY(doc.duplicateLayer(newLayerId()).isNull()); // failed -> no signal
        QCOMPARE(spy.count(), 1);

        const LayerId copyId = doc.duplicateLayer(ia);
        QVERIFY(!copyId.isNull());
        QCOMPARE(spy.count(), 2);

        QVERIFY(doc.reorderLayer(ia, nullptr, 0));
        QCOMPARE(spy.count(), 3);

        QVERIFY(doc.removeLayer(copyId));
        QCOMPARE(spy.count(), 4);
    }

    void revisionBumpsOnlyOnEffectiveChange()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        const LayerId id = a->id();
        QVERIFY(doc.addLayer(std::move(a)));
        const quint64 revAfterAdd = doc.revision();

        QVERIFY(doc.setLayerName(id, QStringLiteral("A"))); // same value
        QCOMPARE(doc.revision(), revAfterAdd);

        QVERIFY(doc.setLayerName(id, QStringLiteral("B")));
        QVERIFY(doc.revision() > revAfterAdd);
    }

    void shapePropertySetters()
    {
        Document doc(200, 200);
        auto shape = makeShape("Rect", ShapeKind::Rectangle);
        const LayerId id = shape->id();
        QVERIFY(doc.addLayer(std::move(shape)));

        QSignalSpy spy(&doc, &Document::layerPropertyChanged);
        QVERIFY(spy.isValid());

        // 1. setShapeFill: altera cor de preenchimento
        const quint64 rev0 = doc.revision();
        QVERIFY(doc.setShapeFill(id, QColor(Qt::red)));
        QCOMPARE(spy.count(), 1);
        QVERIFY(doc.revision() > rev0);
        auto* s = static_cast<ShapeLayer*>(doc.findLayer(id));
        QCOMPARE(s->fill, QColor(Qt::red));

        // Mesmo valor: no-op, não deve emitir sinal nem alterar revisão
        const quint64 rev1 = doc.revision();
        QVERIFY(doc.setShapeFill(id, QColor(Qt::red)));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(doc.revision(), rev1);

        // 2. setShapeStroke: altera cor do contorno
        QVERIFY(doc.setShapeStroke(id, QColor(Qt::blue)));
        QCOMPARE(spy.count(), 2);
        QVERIFY(doc.revision() > rev1);
        QCOMPARE(s->stroke, QColor(Qt::blue));

        // Mesmo stroke: no-op
        const quint64 rev2 = doc.revision();
        QVERIFY(doc.setShapeStroke(id, QColor(Qt::blue)));
        QCOMPARE(spy.count(), 2);
        QCOMPARE(doc.revision(), rev2);

        // 3. setShapeStrokeWidth: altera espessura e clamp >= 0
        QVERIFY(doc.setShapeStrokeWidth(id, 4.5));
        QCOMPARE(spy.count(), 3);
        QCOMPARE(s->strokeWidth, 4.5);

        // Mesma espessura: no-op
        const quint64 rev3 = doc.revision();
        QVERIFY(doc.setShapeStrokeWidth(id, 4.5));
        QCOMPARE(spy.count(), 3);
        QCOMPARE(doc.revision(), rev3);

        // Valor negativo: deve ser clamped para 0.0
        QVERIFY(doc.setShapeStrokeWidth(id, -5.0));
        QCOMPARE(spy.count(), 4);
        QCOMPARE(s->strokeWidth, 0.0);

        // 4. setShapeCornerRadius: altera raio dos cantos
        QVERIFY(doc.setShapeCornerRadius(id, 12.0));
        QCOMPARE(spy.count(), 5);
        QCOMPARE(s->cornerRadius, 12.0);

        // Mesmo raio: no-op
        const quint64 rev4 = doc.revision();
        QVERIFY(doc.setShapeCornerRadius(id, 12.0));
        QCOMPARE(spy.count(), 5);
        QCOMPARE(doc.revision(), rev4);

        // Valor negativo: clamped para 0.0
        QVERIFY(doc.setShapeCornerRadius(id, -10.0));
        QCOMPARE(spy.count(), 6);
        QCOMPARE(s->cornerRadius, 0.0);

        // 5. Rejeita IDs desconhecidos ou camadas que não sejam ShapeLayer
        auto text = makeText("T");
        const LayerId textId = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        QVERIFY(!doc.setShapeFill(textId, QColor(Qt::green)));
        QVERIFY(!doc.setShapeStroke(textId, QColor(Qt::green)));
        QVERIFY(!doc.setShapeStrokeWidth(textId, 2.0));
        QVERIFY(!doc.setShapeCornerRadius(textId, 5.0));

        QVERIFY(!doc.setShapeFill(newLayerId(), QColor(Qt::green)));
        QCOMPARE(spy.count(), 6);
    }

    void purgeUnreferencedAssetsCleansOrphans()
    {
        Document doc(200, 200);
        QImage img(50, 50, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::blue);
        const LayerId asset1 = doc.assets().addImage(img);
        const LayerId asset2 = doc.assets().addImage(img);
        QCOMPARE(doc.assets().assets().size(), 2);

        auto imageLayer = std::make_unique<ImageLayer>();
        imageLayer->assetId = asset1;
        imageLayer->naturalWidth = 50;
        imageLayer->naturalHeight = 50;
        doc.addLayer(std::move(imageLayer));

        const int removed = doc.purgeUnreferencedAssets();
        QCOMPARE(removed, 1);
        QCOMPARE(doc.assets().assets().size(), 1);
        QVERIFY(doc.assets().find(asset1) != nullptr);
        QVERIFY(doc.assets().find(asset2) == nullptr);
    }

    void documentControllerSaveLifecycleWithThumbnail()
    {
        DocumentController controller;
        auto doc = std::make_unique<Document>(400, 300);
        auto shape = makeShape("Rect");
        doc->addLayer(std::move(shape));

        controller.setDocument(std::move(doc));
        QVERIFY(controller.hasDocument());
        QVERIFY(controller.canDiscardChanges());

        controller.setModified(true);
        QVERIFY(!controller.canDiscardChanges());

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString savePath = tempDir.filePath("controller_test.creatorcanvas");

        QImage thumb(160, 120, QImage::Format_ARGB32_Premultiplied);
        thumb.fill(Qt::yellow);

        QString error;
        QVERIFY(controller.saveDocumentAs(savePath, &error, &thumb));
        QVERIFY(QFile::exists(savePath));
        QCOMPARE(controller.currentFilePath(), savePath);
        QVERIFY(!controller.isModified());
        QVERIFY(controller.canDiscardChanges());

        // Verify that loadProjectThumbnail reads the saved thumbnail
        const QImage loadedThumb = cc::loadProjectThumbnail(savePath);
        QVERIFY(!loadedThumb.isNull());
    }

    void documentCheckpointRoundTripsCompleteStateAndAssets()
    {
        Document doc(16, 12, 123);
        QImage pixels(4, 4, QImage::Format_ARGB32);
        pixels.fill(Qt::red);
        const LayerId assetId = doc.assets().addImage(pixels);
        QVERIFY(!assetId.isNull());

        auto image = std::make_unique<ImageLayer>();
        image->name = QStringLiteral("Photo");
        image->assetId = assetId;
        image->naturalWidth = 4;
        image->naturalHeight = 4;
        image->alphaMask = QImage(4, 4, QImage::Format_Alpha8);
        image->alphaMask.fill(255);
        const LayerId imageId = image->id();
        QVERIFY(doc.addLayer(std::move(image)));

        doc.setIccProfile(QByteArray("checkpoint-icc"));
        doc.setCanvasSize(32, 24); // checkpoint created after this state
        QImage selection(doc.width(), doc.height(), QImage::Format_Alpha8);
        selection.fill(255);
        doc.setPixelSelection(selection, SelectionSpace::Document);
        doc.addGuide(Guide{true, 7.0});
        const QUuid savedSelection = doc.restoreSavedSelection(
            QUuid::createUuid(), QStringLiteral("Saved"), selection, SelectionSpace::Document);
        QVERIFY(!savedSelection.isNull());

        LayerComp comp;
        comp.name = QStringLiteral("Before");
        comp.states.push_back(CompLayerState{imageId, false, QPointF(3, 4), 0.5f, BlendMode::Screen});
        doc.addLayerComp(comp);
        WebSlice slice;
        slice.name = QStringLiteral("Slice");
        slice.rect = QRectF(1, 2, 3, 4);
        doc.addWebSlice(slice);

        const QUuid checkpoint = doc.createDocumentVersion(QStringLiteral("Complete"));
        QVERIFY(!checkpoint.isNull());
        QCOMPARE(doc.documentVersions().size(), std::size_t(1));

        QVERIFY(doc.removeLayer(imageId));
        doc.clearGuides();
        doc.clearSavedSelections();
        doc.clearWebSlices();

        QVERIFY(doc.setCanvasSize(8, 8));
        doc.setIccProfile(QByteArray());
        doc.setPixelSelection(QImage());
        QVERIFY(!doc.documentVersions().empty());

        QVERIFY(doc.restoreDocumentVersion(checkpoint));
        QCOMPARE(doc.width(), 32);
        QCOMPARE(doc.height(), 24);
        QCOMPARE(doc.dpi(), 123);
        QCOMPARE(doc.iccProfile(), QByteArray("checkpoint-icc"));
        QVERIFY(doc.findLayer(imageId) != nullptr);
        QVERIFY(doc.assets().find(assetId) != nullptr);
        QVERIFY(!doc.pixelSelection().isNull());
        QVERIFY(!doc.guides().empty());
        QVERIFY(!doc.savedSelections().empty());
        QVERIFY(!doc.layerComps().empty());
        QVERIFY(!doc.webSlices().empty());
        QVERIFY(!doc.documentVersions().empty());   // checkpoints preserved
    }


    void documentCheckpointPersistsAcrossProjectRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Document doc(16, 16);
        auto text = makeText(QStringLiteral("Checkpointed"));
        QVERIFY(doc.addLayer(std::move(text)));
        doc.addGuide(Guide{false, 5.0});
        const QUuid checkpoint = doc.createDocumentVersion(QStringLiteral("Persistent"));
        QVERIFY(!checkpoint.isNull());

        // Change after checkpoint, but persist checkpoint inside project.
        doc.clearGuides();
        const QString path = dir.filePath(QStringLiteral("checkpoint.creatorcanvas"));
        QString error;
        QVERIFY(saveDocument(doc, path, &error));
        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);
        QCOMPARE(loaded->documentVersions().size(), std::size_t(1));
        QCOMPARE(loaded->documentVersions().front().name, QStringLiteral("Persistent"));
        QVERIFY(!loaded->documentVersions().front().snapshot.isEmpty());
        QVERIFY(loaded->restoreDocumentVersion(checkpoint));
        QVERIFY(!loaded->guides().empty());
    }


    void checkpointSnapshotCanRecoverAssetsPurgedFromCurrentDocument()
    {
        Document doc(8, 8);
        QImage pixels(2, 2, QImage::Format_ARGB32);
        pixels.fill(Qt::blue);
        const LayerId assetId = doc.assets().addImage(pixels);
        auto image = std::make_unique<ImageLayer>();
        image->assetId = assetId;
        image->naturalWidth = 2;
        image->naturalHeight = 2;
        const LayerId layerId = image->id();
        QVERIFY(doc.addLayer(std::move(image)));
        const QUuid checkpoint = doc.createDocumentVersion(QStringLiteral("With image"));
        QVERIFY(!checkpoint.isNull());
        QVERIFY(doc.removeLayer(layerId));
        QVERIFY(doc.purgeUnreferencedAssets() > 0);
        QVERIFY(doc.assets().find(assetId) == nullptr);
        QVERIFY(doc.restoreDocumentVersion(checkpoint));
        QVERIFY(doc.findLayer(layerId) != nullptr);
        QVERIFY(doc.assets().find(assetId) != nullptr);
    }

};

QTEST_GUILESS_MAIN(TestDocument)
#include "test_document.moc"
