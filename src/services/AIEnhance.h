#pragma once

#include <QImage>
#include <QString>

namespace cc {

enum class AIEnhanceStatus {
    Ok,
    Unavailable,
    Failed
};

struct AIEnhanceResult {
    AIEnhanceStatus status = AIEnhanceStatus::Failed;
    QImage image;
    QString error;
};

class AIEnhance final {
public:
    /// Optional external AI-enhancement backend. Set CC_AI_ENHANCE_COMMAND to
    /// an executable or PATH name. Contract: `command input.png output.png`.
    /// No model is bundled and no output is written to the user's directory.
    static bool isAvailable();
    static QString backendPath();
    static AIEnhanceResult enhance(const QImage& image, int timeoutMs = 120000);
};

} // namespace cc
