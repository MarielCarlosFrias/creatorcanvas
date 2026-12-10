#pragma once

#include "OCR.h"

#include <QImage>

namespace cc {

/// Fully offline OCR engine. Segments the image into text lines and glyphs
/// (Otsu binarization + projection profiles) and classifies each glyph by
/// template matching against pre-rendered glyph bitmaps embedded as a Qt
/// resource (`:/ocr/glyphs.bin`). No external process, no trained model
/// download, no network. Handles multiple lines, proportional or monospace
/// fonts, arbitrary sizes (glyphs are normalized to a fixed grid) and
/// light-on-dark text. Recognizes printable ASCII.
class OfflineOcr final {
public:
    /// General offline recognition. Returns OCRStatus::Ok with the recognized
    /// text (lines joined by '\n') when at least one glyph matched with
    /// acceptable confidence; OCRStatus::Failed otherwise.
    static OCRResult recognize(const QImage& image);

    /// True when the embedded glyph template resource is present and valid.
    static bool templatesAvailable();
};

} // namespace cc
