#include <QtTest>
#include <QElapsedTimer>

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "imageio/DocumentExporter.h"

using namespace cc;

class TestPerformanceSmoke final : public QObject
{
    Q_OBJECT
private slots:
    void renderManyLayersStaysWithinBudget()
    {
        Document doc(1920, 1080);
        for (int i = 0; i < 40; ++i) {
            auto layer = std::make_unique<TextLayer>();
            layer->name = QStringLiteral("Layer %1").arg(i);
            layer->content = QStringLiteral("CreatorCanvas performance smoke");
            layer->sizePt = 28 + (i % 7) * 4;
            layer->transform.position = QPointF(80 + (i % 8) * 220, 80 + (i / 8) * 180);
            doc.addLayer(std::move(layer));
        }
        QCOMPARE(doc.rootGroup()->children.size(), std::size_t(40));

        QElapsedTimer timer;
        timer.start();
        QString error;
        const QImage first = renderDocumentForExport(doc, 1.0, true, &error);
        const qint64 firstMs = timer.elapsed();
        QVERIFY2(!first.isNull(), qPrintable(error));
        QCOMPARE(first.size(), QSize(1920, 1080));

        timer.restart();
        const QImage cached = renderDocumentForExport(doc, 1.0, true, &error);
        const qint64 cachedMs = timer.elapsed();
        QVERIFY2(!cached.isNull(), qPrintable(error));
        QCOMPARE(cached.size(), first.size());
        QVERIFY(first == cached);

        qInfo() << "[PerformanceSmoke] 40-layer 1920x1080 first render" << firstMs
                << "ms; cached render" << cachedMs << "ms";
        QVERIFY2(firstMs < 15000, "First render exceeded the generous 15 s smoke budget");
        QVERIFY2(cachedMs < 15000, "Cached render exceeded the generous 15 s smoke budget");
    }
};

QTEST_MAIN(TestPerformanceSmoke)
#include "test_performance_smoke.moc"
