#include "core/geometry/PerspectiveTransform.h"

#include <QtTest>

using namespace cc;

class TestPerspectiveTransform final : public QObject {
    Q_OBJECT

private slots:
    void mapsAllCornersToDestination()
    {
        const QPolygonF source{QPointF(0, 0), QPointF(1, 0),
                               QPointF(1, 1), QPointF(0, 1)};
        const QPolygonF destination{QPointF(4, 3), QPointF(24, 5),
                                    QPointF(26, 25), QPointF(3, 22)};
        QPolygonF mapped;
        QVERIFY(PerspectiveTransform::mapQuad(source, destination, mapped));
        QCOMPARE(mapped.size(), 4);
        for (int i = 0; i < 4; ++i) {
            QVERIFY(qAbs(mapped.at(i).x() - destination.at(i).x()) < 1e-6);
            QVERIFY(qAbs(mapped.at(i).y() - destination.at(i).y()) < 1e-6);
        }
    }

    void createsInvertibleProjectiveTransform()
    {
        QTransform transform;
        const QPolygonF source{QPointF(0, 0), QPointF(32, 0),
                               QPointF(32, 32), QPointF(0, 32)};
        const QPolygonF destination{QPointF(4, 4), QPointF(28, 8),
                                    QPointF(30, 30), QPointF(6, 26)};
        QVERIFY(PerspectiveTransform::fromQuads(source, destination, transform));
        bool invertible = false;
        const QTransform inverse = transform.inverted(&invertible);
        QVERIFY(invertible);
        for (int i = 0; i < source.size(); ++i) {
            const QPointF roundTrip = inverse.map(transform.map(source.at(i)));
            QVERIFY(qAbs(roundTrip.x() - source.at(i).x()) < 1e-5);
            QVERIFY(qAbs(roundTrip.y() - source.at(i).y()) < 1e-5);
        }
    }

    void rejectsMalformedAndDegenerateQuads()
    {
        QTransform transform;
        QVERIFY(!PerspectiveTransform::fromQuad(QPolygonF{QPointF(0, 0), QPointF(1, 0),
                                                          QPointF(1, 1)}, transform));
        const QPolygonF concave{QPointF(0, 0), QPointF(2, 0),
                                QPointF(1, 1), QPointF(0, 2)};
        QVERIFY(!PerspectiveTransform::fromQuad(concave, transform));
        QPolygonF mapped;
        QVERIFY(!PerspectiveTransform::mapQuad(QPolygonF{QPointF(0, 0), QPointF(1, 0),
                                                         QPointF(1, 1), QPointF(0, 1)},
                                               QPolygonF{QPointF(0, 0), QPointF(0, 0),
                                                         QPointF(0, 0), QPointF(0, 0)}, mapped));
    }

    void rendersNonNullPerspectiveOutputAndRejectsBadInput()
    {
        QImage source(32, 32, QImage::Format_ARGB32);
        source.fill(Qt::red);
        const QPolygonF destination{QPointF(4, 4), QPointF(28, 4),
                                    QPointF(30, 28), QPointF(4, 26)};
        const MockupWarpResult result = PerspectiveTransform::render(source, destination);
        QVERIFY(!result.image.isNull());
        QVERIFY(result.image.width() >= 1 && result.image.height() >= 1);

        QVERIFY(PerspectiveTransform::render(source, QPolygonF{QPointF(0, 0)}).image.isNull());
        QVERIFY(PerspectiveTransform::render(QImage(), destination).image.isNull());
    }
};

QTEST_GUILESS_MAIN(TestPerspectiveTransform)
#include "test_perspective_transform.moc"
