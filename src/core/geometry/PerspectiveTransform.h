#pragma once

#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QTransform>

#include "core/image/ImageProcessing.h"

namespace cc {

/// Perspective (projective) transforms between four-point quadrilaterals.
class PerspectiveTransform final {
public:
    static bool fromQuads(const QPolygonF& source,
                          const QPolygonF& destination,
                          QTransform& transform)
    {
        return QTransform::quadToQuad(source, destination, transform);
    }

    static bool fromQuad(const QPolygonF& destination, QTransform& transform)
    {
        if (destination.size() != 4)
            return false;
        const QPolygonF source{QPointF(0, 0), QPointF(1, 0),
                               QPointF(1, 1), QPointF(0, 1)};
        return fromQuads(source, destination, transform);
    }

    static bool mapQuad(const QPolygonF& source,
                        const QPolygonF& destination,
                        QPolygonF& mapped)
    {
        QTransform transform;
        if (!fromQuads(source, destination, transform))
            return false;
        mapped = transform.map(source);
        return true;
    }

    /// Render `source` onto a four-corner quadrilateral. The output image is
    /// positioned at `result.topLeft`; coordinates outside the source remain
    /// transparent. Uses the project's exact projective + bilinear renderer.
    static MockupWarpResult render(const QImage& source,
                                   const QPolygonF& destination)
    {
        if (source.isNull() || destination.size() != 4)
            return {};
        QTransform validation;
        if (!fromQuad(destination, validation))
            return {};
        return ImageProcessing::mockupWarp(source, destination, false);
    }
};

} // namespace cc
