#include "imageio/DocumentExporter.h"
#include "core/Document.h"

#include <QtTest>

using namespace cc;

class TestRenderAsync final : public QObject {
    Q_OBJECT

private slots:
    void asyncOutputMatchesSynchronousRender()
    {
        Document document(32, 24, 96);
        const QImage sync = renderDocumentForExport(document, 1.0, true);
        auto future = renderDocumentForExportAsync(document, 1.0, true);
        future.waitForFinished();
        const AsyncRenderDocumentResult result = future.result();
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.image, sync);
        QVERIFY(!result.cancelled);
        QVERIFY(result.error.isEmpty());
    }

    void supportsConcurrentIndependentRenders()
    {
        Document document(16, 16);
        auto first = renderDocumentForExportAsync(document, 1.0);
        auto second = renderDocumentForExportAsync(document, 2.0);
        first.waitForFinished();
        second.waitForFinished();
        QVERIFY2(first.result().ok, qPrintable(first.result().error));
        QVERIFY2(second.result().ok, qPrintable(second.result().error));
        QCOMPARE(first.result().image.size(), QSize(16, 16));
        QCOMPARE(second.result().image.size(), QSize(32, 32));
    }

    void checksCancellation()
    {
        Document document(16, 16);
        auto cancelled = std::make_shared<std::atomic<bool>>(true);
        auto future = renderDocumentForExportAsync(document, 1.0, true, cancelled);
        future.waitForFinished();
        const AsyncRenderDocumentResult result = future.result();
        QVERIFY(!result.ok);
        QVERIFY(result.cancelled);
        QVERIFY(result.image.isNull());
    }

    void returnsRenderingErrors()
    {
        Document document(16, 16);
        auto future = renderDocumentForExportAsync(document, -1.0);
        future.waitForFinished();
        const AsyncRenderDocumentResult result = future.result();
        QVERIFY(!result.ok);
        QVERIFY(!result.error.isEmpty());
        QVERIFY(!result.cancelled);
    }
};

QTEST_GUILESS_MAIN(TestRenderAsync)
#include "test_render_async.moc"
