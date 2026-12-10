#pragma once

#include <QImage>
#include <QString>

namespace cc {

enum class OCRStatus {
    Ok,
    Unavailable,
    Failed
};

struct OCRResult {
    OCRStatus status = OCRStatus::Failed;
    QString text;
    QString error;
    /// Mean glyph-match confidence in [0,1] for the offline engine (0 when
    /// no glyph was classified).
    double confidence = 0.0;
};

class OCR final {
public:
    /// Optional backend: an external `tesseract` executable on PATH. No OCR
    /// library or model is bundled. `language` accepts Tesseract language ids
    /// (for example eng, por, swe, eng+por) when the matching traineddata is
    /// installed. `timeoutMs` bounds startup + recognition; no document
    /// mutation or output file in the user's directory is performed.
    static bool isAvailable();
    static QString backendPath();
    static bool validLanguage(const QString& language);
    static OCRResult recognizeText(const QImage& image,
                                   const QString& language = QStringLiteral("eng"),
                                   int timeoutMs = 60000);

    /// Fully offline general engine (see OfflineOcr): multi-line text,
    /// proportional fonts, embedded pre-rendered glyph templates. No external
    /// process, model download or network.
    /// (recognizeText uses it automatically when no Tesseract is installed.)

    /// Strict fallback for one clean printed monospace line of ASCII letters,
    /// digits and spaces on integer cells. No trained model, external process,
    /// network or arbitrary image scan.
    static OCRResult recognizeSimpleText(const QImage& image);
};

} // namespace cc
