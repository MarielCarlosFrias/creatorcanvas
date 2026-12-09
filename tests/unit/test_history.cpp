#include "core/Document.h"
#include "core/history/CommandStack.h"
#include "core/commands/DocumentCheckpointCommands.h"
#include "core/history/DocumentCommands.h"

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

} // namespace

class TestHistory final : public QObject
{
    Q_OBJECT

private slots:
    void executeRunsRedoImmediately()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto layer = makeText("A");
        const LayerId id = layer->id();

        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(layer)));

        QVERIFY(doc.findLayer(id) != nullptr);
        QCOMPARE(stack.undoCount(), 1);
        QCOMPARE(stack.redoCount(), 0);
        QCOMPARE(stack.nextUndoName(), QStringLiteral("layer.add"));
    }

    void undoRedoAddLayer()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto layer = makeText("A");
        const LayerId id = layer->id();

        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(layer)));
        QVERIFY(doc.findLayer(id) != nullptr);

        stack.undo();
        QVERIFY(doc.findLayer(id) == nullptr);
        QVERIFY(stack.canRedo());

        stack.redo();
        QVERIFY(doc.findLayer(id) != nullptr);
        QCOMPARE(doc.indexOf(id), 0);
    }

    void undoRedoRemoveLayerRestoresPosition()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        auto c = makeText("C");
        const LayerId ib = b->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));
        QVERIFY(doc.addLayer(std::move(c)));

        CommandStack stack;
        stack.execute(std::make_unique<RemoveLayerCommand>(doc, ib));
        QVERIFY(doc.findLayer(ib) == nullptr);

        stack.undo();
        QVERIFY(doc.findLayer(ib) != nullptr);
        QVERIFY(doc.parentOf(ib) == doc.rootGroup());
        QCOMPARE(doc.indexOf(ib), 1);

        stack.redo();
        QVERIFY(doc.findLayer(ib) == nullptr);
    }

    void undoRedoReorder()
    {
        Document doc(100, 100);
        auto a = makeText("A");
        auto b = makeText("B");
        auto c = makeText("C");
        const LayerId ia = a->id();
        QVERIFY(doc.addLayer(std::move(a)));
        QVERIFY(doc.addLayer(std::move(b)));
        QVERIFY(doc.addLayer(std::move(c)));

        CommandStack stack;
        stack.execute(std::make_unique<ReorderLayerCommand>(doc, ia, nullptr, 2));
        QCOMPARE(doc.indexOf(ia), 2);

        stack.undo();
        QCOMPARE(doc.indexOf(ia), 0);

        stack.redo();
        QCOMPARE(doc.indexOf(ia), 2);
    }

    void undoRedoDuplicateKeepsStableIds()
    {
        Document doc(100, 100);
        auto text = makeText("Title");
        text->content = QStringLiteral("Hello");
        const LayerId originalId = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        CommandStack stack;
        auto cmd = std::make_unique<DuplicateLayerCommand>(doc, originalId);
        DuplicateLayerCommand* rawCmd = cmd.get();
        stack.execute(std::move(cmd));

        const LayerId copyId = rawCmd->copyId();
        QVERIFY(!copyId.isNull());
        QCOMPARE(doc.indexOf(copyId), 1);
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(copyId))->content,
                 QStringLiteral("Hello"));

        stack.undo();
        QVERIFY(doc.findLayer(copyId) == nullptr);

        stack.redo();
        auto* copy = static_cast<TextLayer*>(doc.findLayer(copyId));
        QVERIFY(copy != nullptr);
        QCOMPARE(copy->name, QStringLiteral("Title copy"));
        QCOMPARE(doc.indexOf(copyId), 1);
    }

    void undoRedoPropertyCommands()
    {
        Document doc(100, 100);
        auto text = makeText("T");
        const LayerId id = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        CommandStack stack;
        auto* layer = static_cast<TextLayer*>(doc.findLayer(id));

        using RenameCmd = LayerPropertyCommand<QString>;
        stack.execute(std::make_unique<RenameCmd>(
            doc, id, QStringLiteral("layer.rename"), &Document::setLayerName,
            QStringLiteral("T"), QStringLiteral("Big")));
        QCOMPARE(layer->name, QStringLiteral("Big"));
        stack.undo();
        QCOMPARE(layer->name, QStringLiteral("T"));
        stack.redo();
        QCOMPARE(layer->name, QStringLiteral("Big"));

        using VisibilityCmd = LayerPropertyCommand<bool>;
        stack.execute(std::make_unique<VisibilityCmd>(
            doc, id, QStringLiteral("layer.visible"),
            &Document::setLayerVisible, true, false));
        QCOMPARE(layer->visible, false);
        stack.undo();
        QCOMPARE(layer->visible, true);

        using OpacityCmd = LayerPropertyCommand<float>;
        stack.execute(std::make_unique<OpacityCmd>(
            doc, id, QStringLiteral("layer.opacity"),
            &Document::setLayerOpacity, 1.0f, 0.25f));
        QCOMPARE(layer->opacity(), 0.25f);
        stack.undo();
        QCOMPARE(layer->opacity(), 1.0f);

        using BlendCmd = LayerPropertyCommand<BlendMode>;
        stack.execute(std::make_unique<BlendCmd>(
            doc, id, QStringLiteral("layer.blendMode"),
            &Document::setLayerBlendMode, BlendMode::Normal,
            BlendMode::Multiply));
        QCOMPARE(static_cast<int>(layer->blendMode),
                 static_cast<int>(BlendMode::Multiply));
        stack.undo();
        QCOMPARE(static_cast<int>(layer->blendMode),
                 static_cast<int>(BlendMode::Normal));

        stack.undo();
        stack.undo();
        stack.undo();
        QCOMPARE(layer->name, QStringLiteral("T"));
        QCOMPARE(layer->visible, true);
        QCOMPARE(layer->opacity(), 1.0f);
    }

    void newExecuteClearsRedoStack()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto a = makeText("A");
        const LayerId idA = a->id();
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(a)));

        stack.undo();
        QVERIFY(stack.canRedo());

        auto b = makeText("B");
        const LayerId idB = b->id();
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(b)));
        QVERIFY(!stack.canRedo());

        stack.redo();
        QVERIFY(doc.findLayer(idB) != nullptr);
        QCOMPARE(stack.undoCount(), 1);

        stack.undo();
        QVERIFY(doc.findLayer(idB) == nullptr);
        QVERIFY(doc.findLayer(idA) == nullptr);
    }

    void limitDropsOldestCommand()
    {
        Document doc(100, 100);
        auto text = makeText("T");
        const LayerId id = text->id();
        QVERIFY(doc.addLayer(std::move(text)));

        CommandStack stack(2);
        using RenameCmd = LayerPropertyCommand<QString>;
        stack.execute(std::make_unique<RenameCmd>(
            doc, id, QStringLiteral("layer.rename"), &Document::setLayerName,
            QStringLiteral("v0"), QStringLiteral("v1")));
        stack.execute(std::make_unique<RenameCmd>(
            doc, id, QStringLiteral("layer.rename"), &Document::setLayerName,
            QStringLiteral("v1"), QStringLiteral("v2")));
        stack.execute(std::make_unique<RenameCmd>(
            doc, id, QStringLiteral("layer.rename"), &Document::setLayerName,
            QStringLiteral("v2"), QStringLiteral("v3")));
        QCOMPARE(stack.undoCount(), 2);
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(id))->name,
                 QStringLiteral("v3"));

        stack.undo();
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(id))->name,
                 QStringLiteral("v2"));
        stack.undo();
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(id))->name,
                 QStringLiteral("v1"));
        QVERIFY(!stack.canUndo());

        stack.redo();
        stack.redo();
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(id))->name,
                 QStringLiteral("v3"));
    }

    void signalsEmittedOnTransitions()
    {
        Document doc(100, 100);
        CommandStack stack;
        QSignalSpy undoSpy(&stack, &CommandStack::canUndoChanged);
        QSignalSpy redoSpy(&stack, &CommandStack::canRedoChanged);
        QVERIFY(undoSpy.isValid() && redoSpy.isValid());

        auto a = makeText("A");
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(a)));
        QCOMPARE(undoSpy.count(), 1);
        QCOMPARE(redoSpy.count(), 0);

        stack.undo();
        QCOMPARE(undoSpy.count(), 2);
        QCOMPARE(redoSpy.count(), 1);

        stack.redo();
        QCOMPARE(undoSpy.count(), 3);
        QCOMPARE(redoSpy.count(), 2);

        auto b = makeText("B");
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(b)));
        QCOMPARE(undoSpy.count(), 3);
        QCOMPARE(redoSpy.count(), 2);
    }

    void emptyStackOperationsAreSafe()
    {
        Document doc(100, 100);
        CommandStack stack;
        stack.undo();
        stack.redo();
        stack.clear();
        QVERIFY(stack.nextUndoName().isEmpty());
        QVERIFY(stack.nextRedoName().isEmpty());
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(0));
    }

    void clearDropsHistoryButKeepsEffects()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto a = makeText("A");
        const LayerId id = a->id();
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(a)));

        stack.clear();
        QVERIFY(!stack.canUndo());
        QVERIFY(!stack.canRedo());
        QVERIFY(doc.findLayer(id) != nullptr);
    }

    void interleavedGoldenScenario()
    {
        Document doc(1280, 720);
        CommandStack stack;

        auto bg = std::make_unique<BackgroundLayer>();
        const LayerId bgId = bg->id();
        bg->name = QStringLiteral("Background");
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(bg)));

        auto title = makeText("Title");
        const LayerId titleId = title->id();
        title->content = QStringLiteral("Hello");
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(title)));

        using RenameCmd = LayerPropertyCommand<QString>;
        stack.execute(std::make_unique<RenameCmd>(
            doc, titleId, QStringLiteral("layer.rename"),
            &Document::setLayerName, QStringLiteral("Title"),
            QStringLiteral("Main Title")));

        stack.execute(std::make_unique<ReorderLayerCommand>(doc, titleId,
                                                            nullptr, 0));
        QCOMPARE(doc.indexOf(titleId), 0);
        QCOMPARE(doc.indexOf(bgId), 1);

        stack.undo();
        QCOMPARE(doc.indexOf(titleId), 1);
        QCOMPARE(doc.indexOf(bgId), 0);

        stack.undo();
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(titleId))->name,
                 QStringLiteral("Title"));

        stack.undo();
        QVERIFY(doc.findLayer(titleId) == nullptr);
        QVERIFY(doc.findLayer(bgId) != nullptr);

        stack.undo();
        QVERIFY(doc.findLayer(bgId) == nullptr);
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(0));
        QVERIFY(!stack.canUndo());

        stack.redo();
        QVERIFY(doc.findLayer(bgId) != nullptr);
        stack.redo();
        QVERIFY(doc.findLayer(titleId) != nullptr);
        stack.redo();
        QCOMPARE(static_cast<TextLayer*>(doc.findLayer(titleId))->name,
                 QStringLiteral("Main Title"));
        stack.redo();
        QCOMPARE(doc.indexOf(titleId), 0);
        QVERIFY(!stack.canRedo());
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(2));
    }

    void jumpToStateAndCommandNameAt()
    {
        Document doc(100, 100);
        CommandStack stack;

        auto a = makeText("A");
        auto b = makeText("B");
        auto c = makeText("C");
        const LayerId idA = a->id();
        const LayerId idB = b->id();
        const LayerId idC = c->id();

        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(a)));
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(b)));
        stack.execute(std::make_unique<AddLayerCommand>(doc, std::move(c)));

        QCOMPARE(stack.totalCount(), 3);
        QCOMPARE(stack.currentIndex(), 3);
        QCOMPARE(stack.commandNameAt(0), QStringLiteral("layer.add"));
        QCOMPARE(stack.commandNameAt(1), QStringLiteral("layer.add"));
        QCOMPARE(stack.commandNameAt(2), QStringLiteral("layer.add"));

        // Jump to state 1 (only A should exist)
        stack.jumpToState(1);
        QCOMPARE(stack.currentIndex(), 1);
        QCOMPARE(stack.undoCount(), 1);
        QCOMPARE(stack.redoCount(), 2);
        QVERIFY(doc.findLayer(idA) != nullptr);
        QVERIFY(doc.findLayer(idB) == nullptr);
        QVERIFY(doc.findLayer(idC) == nullptr);

        // Names should remain intact across undo/redo boundaries
        QCOMPARE(stack.commandNameAt(0), QStringLiteral("layer.add"));
        QCOMPARE(stack.commandNameAt(1), QStringLiteral("layer.add"));
        QCOMPARE(stack.commandNameAt(2), QStringLiteral("layer.add"));

        // Jump to state 0 (initial document state, nothing exists)
        stack.jumpToState(0);
        QCOMPARE(stack.currentIndex(), 0);
        QCOMPARE(stack.undoCount(), 0);
        QCOMPARE(stack.redoCount(), 3);
        QVERIFY(doc.findLayer(idA) == nullptr);

        // Jump to state 3 (all exist)
        stack.jumpToState(3);
        QCOMPARE(stack.currentIndex(), 3);
        QCOMPARE(stack.undoCount(), 3);
        QCOMPARE(stack.redoCount(), 0);
        QVERIFY(doc.findLayer(idA) != nullptr);
        QVERIFY(doc.findLayer(idB) != nullptr);
        QVERIFY(doc.findLayer(idC) != nullptr);
    }

    void testCompoundCommand()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto l1 = makeText("L1");
        auto l2 = makeText("L2");
        const LayerId id1 = l1->id();
        const LayerId id2 = l2->id();

        doc.addLayer(std::move(l1));
        doc.addLayer(std::move(l2));

        auto compound = std::make_unique<CompoundCommand>(QStringLiteral("test.compound"));
        AffineTransform t1;
        t1.position = QPointF(10, 10);
        compound->addCommand(std::make_unique<SetLayerTransformCommand>(doc, id1, AffineTransform{}, t1));

        AffineTransform t2;
        t2.position = QPointF(20, 20);
        compound->addCommand(std::make_unique<SetLayerTransformCommand>(doc, id2, AffineTransform{}, t2));

        stack.execute(std::move(compound));
        QCOMPARE(stack.undoCount(), 1);
        QCOMPARE(doc.findLayer(id1)->transform.position, QPointF(10, 10));
        QCOMPARE(doc.findLayer(id2)->transform.position, QPointF(20, 20));

        stack.undo();
        QCOMPARE(stack.undoCount(), 0);
        QCOMPARE(doc.findLayer(id1)->transform.position, QPointF(0, 0));
        QCOMPARE(doc.findLayer(id2)->transform.position, QPointF(0, 0));

        stack.redo();
        QCOMPARE(doc.findLayer(id1)->transform.position, QPointF(10, 10));
        QCOMPARE(doc.findLayer(id2)->transform.position, QPointF(20, 20));
    }

    void testGroupLayersCommand()
    {
        Document doc(100, 100);
        CommandStack stack;
        auto l1 = makeText("L1");
        auto l2 = makeText("L2");
        const LayerId id1 = l1->id();
        const LayerId id2 = l2->id();

        doc.addLayer(std::move(l1));
        doc.addLayer(std::move(l2));

        auto groupCmd = std::make_unique<GroupLayersCommand>(doc, QList<LayerId>{id1, id2}, QStringLiteral("MyGroup"));
        const LayerId gid = groupCmd->groupId();
        stack.execute(std::move(groupCmd));

        QCOMPARE(stack.undoCount(), 1);
        Layer* grp = doc.findLayer(gid);
        QVERIFY(grp != nullptr);
        QCOMPARE(grp->type(), LayerType::Group);
        auto* g = static_cast<GroupLayer*>(grp);
        QCOMPARE(static_cast<int>(g->children.size()), 2);
        QCOMPARE(g->children[0]->id(), id1);
        QCOMPARE(g->children[1]->id(), id2);

        // Undo grouping: layers must return to root
        stack.undo();
        QCOMPARE(stack.undoCount(), 0);
        QVERIFY(doc.findLayer(gid) == nullptr);
        QVERIFY(doc.findLayer(id1) != nullptr);
        QVERIFY(doc.findLayer(id2) != nullptr);
        QCOMPARE(doc.rootGroup()->children.size(), static_cast<std::size_t>(2));

        // Redo grouping: group restored
        stack.redo();
        QCOMPARE(stack.undoCount(), 1);
        QVERIFY(doc.findLayer(gid) != nullptr);
    }

    void assetGcPurgesOnlyOrphans()
    {
        // Regressão do GC: assets que só a pilha mantinha vivos eram
        // gravados para sempre no arquivo salvo.
        Document doc(64, 64);
        CommandStack stack(10);

        QImage img(4, 4, QImage::Format_ARGB32);
        img.fill(Qt::red);
        const LayerId assetA = doc.assets().addImage(img);

        auto layer = std::make_unique<ImageLayer>();
        const LayerId layerId = layer->id();
        layer->assetId = assetA;
        layer->naturalWidth = 4;
        layer->naturalHeight = 4;
        QVERIFY(doc.addLayer(std::move(layer)));
        QCOMPARE(doc.assets().assets().size(), 1);

        // O mesmo purge do MainWindow: órfãs não referenciadas pelo doc.
        QSet<LayerId> purged;
        QObject::connect(&stack, &CommandStack::assetsOrphaned,
                         &stack, [&](const QSet<QUuid>& ids) {
                             const auto referenced = doc.referencedAssetIds();
                             for (const auto& id : ids) {
                                 if (!referenced.contains(id)) {
                                     doc.assets().remove(id);
                                     purged.insert(id);
                                 }
                             }
                         });

        // Filtro destrutivo: A -> B
        const LayerId assetB = doc.assets().addImage(img);
        stack.execute(std::make_unique<SetLayerImageAssetCommand>(
            doc, layerId, assetA, 4, 4, assetB, 4, 4));
        QCOMPARE(doc.assets().assets().size(), 2);
        QVERIFY(purged.isEmpty());

        // Undo volta a camada para A; B sobrevive só no redo.
        stack.undo();
        QCOMPARE(static_cast<const ImageLayer*>(doc.findLayer(layerId))->assetId, assetA);
        QCOMPARE(doc.assets().assets().size(), 2);

        // Nova ação descarta o redo: B vira órfã e é coletada.
        stack.execute(std::make_unique<LayerPropertyCommand<QString>>(
            doc, layerId, QStringLiteral("layer.name"),
            &Document::setLayerName, QStringLiteral("img"),
            QStringLiteral("renamed")));
        QCOMPARE(doc.assets().assets().size(), 1);
        QVERIFY(purged.contains(assetB));
        QVERIFY(!purged.contains(assetA));
        QVERIFY(doc.assets().find(assetA) != nullptr);
        QVERIFY(doc.assets().find(assetB) == nullptr);

        // Undo do rename não deve trazer B de volta (comando segue vivo
        // com o id — apenas inverte o estado nominal).
        stack.undo();
        QCOMPARE(doc.assets().assets().size(), 1);
    }

    void savedCheckpointFollowsUndoRedoAndClearsOnNewEdit()
    {
        Document doc(100, 100);
        auto layer = makeText(QStringLiteral("A"));
        const LayerId id = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack stack;
        stack.markClean();
        QVERIFY(stack.isClean());

        stack.execute(std::make_unique<LayerPropertyCommand<QString>>(
            doc, id, QStringLiteral("layer.name"), &Document::setLayerName,
            QStringLiteral("A"), QStringLiteral("B")));
        QVERIFY(!stack.isClean());

        stack.undo();
        QVERIFY(stack.isClean());
        stack.redo();
        QVERIFY(!stack.isClean());
        stack.undo();
        QVERIFY(stack.isClean());

        stack.execute(std::make_unique<LayerPropertyCommand<QString>>(
            doc, id, QStringLiteral("layer.name"), &Document::setLayerName,
            QStringLiteral("A"), QStringLiteral("C")));
        QVERIFY(!stack.isClean());
        stack.undo();
        QVERIFY(stack.isClean());
    }

    void mergedEditAfterSavedCheckpointCannotReturnToCheckpoint()
    {
        Document doc(100, 100);
        auto layer = makeText(QStringLiteral("A"));
        const LayerId id = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack stack;
        stack.execute(std::make_unique<LayerPropertyCommand<QString>>(
            doc, id, QStringLiteral("layer.text"), &Document::setLayerName,
            QStringLiteral("A"), QStringLiteral("B")));
        stack.markClean();

        stack.execute(std::make_unique<LayerPropertyCommand<QString>>(
            doc, id, QStringLiteral("layer.text"), &Document::setLayerName,
            QStringLiteral("B"), QStringLiteral("C")));
        QVERIFY(!stack.isClean());
        stack.undo();
        QVERIFY(!stack.isClean());   // saved B não pode ser recuperado por undo
        QCOMPARE(doc.findLayer(id)->name, QStringLiteral("A"));
    }


    void restoreDocumentCheckpointIsOneUndoRedoStep()
    {
        Document doc(32, 32);
        auto layer = makeText(QStringLiteral("Original"));
        const LayerId id = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        doc.addGuide(Guide{true, 3.0});

        const QUuid checkpoint = doc.createDocumentVersion(QStringLiteral("Target"));
        QVERIFY(!checkpoint.isNull());

        QVERIFY(doc.setLayerName(id, QStringLiteral("Changed")));
        doc.clearGuides();

        CommandStack stack;
        stack.execute(std::make_unique<RestoreDocumentVersionCommand>(doc, checkpoint));
        QCOMPARE(doc.findLayer(id)->name, QStringLiteral("Original"));
        QVERIFY(!doc.guides().empty());

        stack.undo();
        QCOMPARE(doc.findLayer(id)->name, QStringLiteral("Changed"));
        QVERIFY(doc.guides().empty());

        stack.redo();
        QCOMPARE(doc.findLayer(id)->name, QStringLiteral("Original"));
        QVERIFY(!doc.guides().empty());
    }

};

QTEST_GUILESS_MAIN(TestHistory)
#include "test_history.moc"
