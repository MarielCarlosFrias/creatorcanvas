#include <QtTest>
#include <QTemporaryDir>
#include <QImage>

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "ui/exportcoordinator.h"
#include "ui/batchcoordinator.h"
#include "ui/mainwindowutil.h"

using namespace cc;

class TestCoordinators final : public QObject
{
    Q_OBJECT
private slots:
    void exportPathRules()
    {
        QCOMPARE(ExportCoordinator::normalizedExportPath(QStringLiteral("/tmp/a"), QStringLiteral("png")),
                 QStringLiteral("/tmp/a.png"));
        QCOMPARE(ExportCoordinator::normalizedExportPath(QStringLiteral("/tmp/a.PNG"), QStringLiteral("png")),
                 QStringLiteral("/tmp/a.PNG"));
        QCOMPARE(ExportCoordinator::normalizedExportPath(QStringLiteral("/tmp/a.jpg"), QStringLiteral("jpeg")),
                 QStringLiteral("/tmp/a.jpg"));
        QCOMPARE(ExportCoordinator::normalizedExportPath(QStringLiteral("/tmp/a"), QStringLiteral("jpeg")),
                 QStringLiteral("/tmp/a.jpeg"));
        QVERIFY(ExportCoordinator::fileFilterForFormat(QStringLiteral("jpeg")).contains(QStringLiteral("*.jpg")));
        QVERIFY(ExportCoordinator::fileFilterForFormat(QStringLiteral("png")).contains(QStringLiteral("*.png")));
    }

    void sanitizeFileStemRemovesUnsafeCharacters()
    {
        QCOMPARE(ExportCoordinator::sanitizeFileStem(QStringLiteral("a/b:c*d?e\"f<g>h|i")),
                 QStringLiteral("a_b_c_d_e_f_g_h_i"));
        QCOMPARE(ExportCoordinator::sanitizeFileStem(QStringLiteral("  ... ")),
                 QStringLiteral("export"));
        QCOMPARE(ExportCoordinator::sanitizeFileStem(QStringLiteral("  nome  "), QStringLiteral("layer")),
                 QStringLiteral("nome"));
    }

    void exportDefaultNameUsesSelectedLayer()
    {
        Document doc(64, 64);
        auto layer = std::make_unique<TextLayer>();
        layer->name = QStringLiteral("My Layer");
        layer->content = QStringLiteral("demo");
        const LayerId id = layer->id();
        doc.addLayer(std::move(layer));

        ExportSettings settings;
        QCOMPARE(ExportCoordinator::defaultExportName(&doc, settings), QStringLiteral("export"));
        settings.exportSelectedLayerOnly = true;
        settings.selectedLayerId = id;
        QCOMPARE(ExportCoordinator::defaultExportName(&doc, settings), QStringLiteral("My Layer"));
    }

    void batchOutputPathAndMissingFile()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString input = dir.filePath(QStringLiteral("photo.png"));
        QImage img(16, 16, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::red);
        QVERIFY(img.save(input, "PNG"));

        BatchJob job;
        job.files = {input, dir.filePath(QStringLiteral("missing.png"))};
        job.outputDir = dir.path();
        job.operations = {QStringLiteral("resize")};
        job.resizeSize = QSize(8, 8);
        job.keepAspectRatio = false;
        job.outputFormat = QByteArray("png");
        job.overwrite = true;

        QCOMPARE(BatchCoordinator::outputPathFor(job, input),
                 dir.filePath(QStringLiteral("photo.png")));

        const BatchRunSummary summary = BatchCoordinator::run(
            job, nullptr, [](int, const QString&) { return true; });
        QCOMPARE(summary.processed, 2);
        QCOMPARE(summary.succeeded, 1);
        QCOMPARE(summary.errors.size(), 1);
        QVERIFY(!summary.canceled);
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("photo.png"))));
    }

    void exportInitialDirAndQuickPngSettings()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QCOMPARE(ExportCoordinator::initialExportDir(dir.path(), QString(), QStringLiteral("/tmp/suggested")),
                 QStringLiteral("/tmp/suggested"));
        QCOMPARE(ExportCoordinator::initialExportDir(dir.path(), QString()), dir.path());
        QCOMPARE(ExportCoordinator::initialExportDir(QString(), dir.filePath(QStringLiteral("proj.creatorcanvas"))),
                 dir.path());
        const ExportSettings doc = ExportCoordinator::quickPngSettings();
        QCOMPARE(doc.format, QStringLiteral("png"));
        QCOMPARE(doc.quality, 95);
        QVERIFY(doc.transparent);
        QVERIFY(!doc.exportSelectedLayerOnly);
        const QUuid id = QUuid::createUuid();
        const ExportSettings layer = ExportCoordinator::quickPngSettings(true, id);
        QVERIFY(layer.exportSelectedLayerOnly);
        QCOMPARE(layer.selectedLayerId, id);
    }

    void batchValidationRejectsIncompleteJobs()
    {
        BatchJob job;
        QVERIFY(!BatchCoordinator::validateJob(job).isEmpty());
        job.files = {QStringLiteral("/tmp/a.png")};
        QVERIFY(!BatchCoordinator::validateJob(job).isEmpty());
        job.outputDir = QStringLiteral("/tmp");
        QVERIFY(!BatchCoordinator::validateJob(job).isEmpty());
        job.operations = {QStringLiteral("resize")};
        QVERIFY(BatchCoordinator::validateJob(job).contains(QStringLiteral("dimensions")));
        job.resizeSize = QSize(8, 8);
        QVERIFY(BatchCoordinator::validateJob(job).isEmpty());
    }

    void mainWindowUtilsAreTestable()
    {
        QCOMPARE(withPngSuffix(QStringLiteral("/tmp/a")), QStringLiteral("/tmp/a.png"));
        QCOMPARE(withPngSuffix(QStringLiteral("/tmp/a.PNG")), QStringLiteral("/tmp/a.PNG"));
        Document doc(640, 360);
        const QImage thumb = generateThumbnail(doc);
        QVERIFY(!thumb.isNull());
        QVERIFY(thumb.width() <= 320 && thumb.height() <= 180);
        QCOMPARE(thumb.width(), 320);
        QCOMPARE(thumb.height(), 180);
    }

    void responsivePlanMatchesBreakpoints()
    {
        const ResponsivePlan small = computeResponsivePlan(800, 520);
        QVERIFY(small.ultraCompact);
        QCOMPARE(small.dockWidth, 285);
        QVERIFY(small.tabbedOnboarding);
        QVERIFY(small.minimalStatus);
        QVERIFY(small.narrowTools);
        QCOMPARE(small.verticalIconSize, 16);
        QCOMPARE(small.compactIconSize, 22);
        QCOMPARE(small.quickIconSize, 24);
        QVERIFY(small.compactToolOptions);

        const ResponsivePlan large = computeResponsivePlan(1600, 1000);
        QVERIFY(!large.ultraCompact);
        QCOMPARE(large.dockWidth, 400);
        QVERIFY(!large.tabbedOnboarding);
        QVERIFY(!large.minimalStatus);
        QVERIFY(!large.narrowTools);
        QCOMPARE(large.verticalIconSize, 28);
        QCOMPARE(large.compactIconSize, 24);
        QCOMPARE(large.quickIconSize, 24);
        QVERIFY(!large.compactToolOptions);
    }

    void batchCancellationIsReported()
    {
        BatchJob job;
        job.files = {QStringLiteral("/tmp/a.png"), QStringLiteral("/tmp/b.png")};
        job.outputDir = QStringLiteral("/tmp");
        job.operations = {QStringLiteral("resize")};
        job.resizeSize = QSize(2, 2);
        job.overwrite = true;
        int calls = 0;
        const BatchRunSummary summary = BatchCoordinator::run(
            job, nullptr, [&calls](int, const QString&) { ++calls; return false; });
        QCOMPARE(calls, 1);
        QVERIFY(summary.canceled);
        QCOMPARE(summary.processed, 0);
    }
};

QTEST_MAIN(TestCoordinators)
#include "test_coordinators.moc"
