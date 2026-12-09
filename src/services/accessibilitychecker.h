#pragma once

#include <QString>
#include <QVector>

#include "core/layers/Layer.h"

namespace cc {

class Document;

struct AccessibilityFinding {
    QString id;          // stable check id
    QString layerName;
    QString messageKey;  // i18n key under editor
    QString detail;      // optional value inserted with %1
    LayerId layerId;
};

/// Checks lightweight, non-destructive accessibility issues. Does not modify
/// the document. Contrast checks only solid backgrounds; image backgrounds
/// are intentionally skipped rather than guessed.
QVector<AccessibilityFinding> checkAccessibility(const Document& document);

/// WCAG relative-luminance contrast ratio, 1..21.
double colorContrastRatio(const QColor& first, const QColor& second);

} // namespace cc
