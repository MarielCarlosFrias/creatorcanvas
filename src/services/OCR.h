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
};

} // namespace cc
