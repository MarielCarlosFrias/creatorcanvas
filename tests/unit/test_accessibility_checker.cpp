#include <QtTest>

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "services/accessibilitychecker.h"

using namespace cc;

class TestAccessibilityChecker final : public QObject
{
    Q_OBJECT

private slots:
    void contrastRatioMatchesWcagExtremes()
    {
        QCOMPARE(colorContrastRatio(Qt::black, Qt::white), 21.0);
        QCOMPARE(colorContrastRatio(Qt::white, Qt::white), 1.0);
    }

    void findsSmallFaintUnnamedTextAndLowContrast()
    {
        Document doc(400, 300);
        auto background = std::make_unique<BackgroundLayer>();
        background->name = QStringLiteral("Background");
        background->fill = Qt::white;
        QVERIFY(doc.addLayer(std::move(background)));

        auto text = std::make_unique<TextLayer>();
        text->name = QString(); // unnamed
        text->content = QStringLiteral("Hello");
        text->sizePt = 10.0;
        text->color = Qt::white; // invisible on white + low contrast + not faint
        QVERIFY(doc.addLayer(std::move(text)));

        const QVector<AccessibilityFinding> findings = checkAccessibility(doc);
        auto has = [&findings](const QString& id) {
            for (const auto& finding : findings)
                if (finding.id == id) return true;
            return false;
        };
        QVERIFY(has(QStringLiteral("unnamedLayer")));
        QVERIFY(has(QStringLiteral("smallText")));
        QVERIFY(has(QStringLiteral("lowContrast")));
        QVERIFY(!has(QStringLiteral("faintText"))); // alpha 255
    }

    void acceptsAccessibleNamedText()
    {
        Document doc(400, 300);
        auto background = std::make_unique<BackgroundLayer>();
        background->name = QStringLiteral("Background");
        background->fill = Qt::white;
        QVERIFY(doc.addLayer(std::move(background)));
        auto text = std::make_unique<TextLayer>();
        text->name = QStringLiteral("Title");
        text->content = QStringLiteral("Hello");
        text->sizePt = 24.0;
        text->color = Qt::black;
        text->transform.position = QPointF(20, 20);
        QVERIFY(doc.addLayer(std::move(text)));

        const QVector<AccessibilityFinding> findings = checkAccessibility(doc);
        for (const auto& finding : findings) {
            // There can still be off-canvas/structure findings; only reject
            // findings concerning our accessible text layer.
            if (finding.layerName == QStringLiteral("Title"))
                QVERIFY(finding.id != QStringLiteral("lowContrast"));
        }
    }
};

QTEST_GUILESS_MAIN(TestAccessibilityChecker)
#include "test_accessibility_checker.moc"
