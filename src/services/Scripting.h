#pragma once

#include <QByteArray>
#include <QString>

#include "MacroRecorder.h"

namespace cc {

struct ScriptParseResult {
    QList<MacroStep> steps;
    QStringList errors;
    bool ok = false;
};

struct ScriptRunResult {
    int failedStep = -1; // zero-based, -1 on success / parse failure
    QString error;
    bool ok = false;
};

class Scripting final {
public:
    static constexpr int kMaxSteps = 10000;

    /// Safe local macro format (not arbitrary JavaScript/Python/shell):
    /// { "version": 1, "steps": [ { "action": "edit.copy", "parameters": {} } ] }
    static ScriptParseResult parse(const QByteArray& json);
    static bool validActionId(const QString& actionId);
    static ScriptRunResult run(const QByteArray& json, const MacroRecorder::Handler& handler);
};

} // namespace cc
