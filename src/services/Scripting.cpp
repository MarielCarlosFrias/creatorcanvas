#include "Scripting.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>

namespace cc {

bool Scripting::validActionId(const QString& actionId)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^[A-Za-z][A-Za-z0-9_.-]{0,127}$)"));
    return pattern.match(actionId).hasMatch();
}

ScriptParseResult Scripting::parse(const QByteArray& json)
{
    ScriptParseResult result;
    if (json.isEmpty()) {
        result.errors << QStringLiteral("Script is empty.");
        return result;
    }
    if (json.size() > 4 * 1024 * 1024) {
        result.errors << QStringLiteral("Script exceeds 4 MiB.");
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.errors << QStringLiteral("JSON parse error at %1: %2")
                             .arg(parseError.offset).arg(parseError.errorString());
        return result;
    }
    if (!document.isObject()) {
        result.errors << QStringLiteral("Script root must be a JSON object.");
        return result;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt(-1) != 1
        || !root.value(QStringLiteral("version")).isDouble()) {
        result.errors << QStringLiteral("Script version must be integer 1.");
    }
    if (root.contains(QStringLiteral("name"))
        && !root.value(QStringLiteral("name")).isString())
        result.errors << QStringLiteral("Script name must be a string.");

    const QJsonValue stepsValue = root.value(QStringLiteral("steps"));
    if (!stepsValue.isArray()) {
        result.errors << QStringLiteral("Script steps must be an array.");
        return result;
    }
    const QJsonArray steps = stepsValue.toArray();
    if (steps.isEmpty())
        result.errors << QStringLiteral("Script contains no steps.");
    if (steps.size() > kMaxSteps)
        result.errors << QStringLiteral("Script exceeds %1 steps.").arg(kMaxSteps);

    const int limit = qMin(steps.size(), kMaxSteps);
    for (int i = 0; i < limit; ++i) {
        const QJsonValue value = steps.at(i);
        if (!value.isObject()) {
            result.errors << QStringLiteral("Step %1 must be an object.").arg(i + 1);
            continue;
        }
        const QJsonObject object = value.toObject();
        const QJsonValue actionValue = object.value(QStringLiteral("action"));
        const QString action = actionValue.toString();
        if (!actionValue.isString() || !validActionId(action)) {
            result.errors << QStringLiteral("Step %1 has an invalid action id.").arg(i + 1);
            continue;
        }
        if (action.startsWith(QStringLiteral("macro."))) {
            result.errors << QStringLiteral("Step %1 cannot invoke macro controls.").arg(i + 1);
            continue;
        }

        QVariantMap parameters;
        const QJsonValue parametersValue = object.value(QStringLiteral("parameters"));
        if (parametersValue.isUndefined()) {
            // Empty parameters are allowed.
        } else if (parametersValue.isObject()) {
            parameters = parametersValue.toObject().toVariantMap();
        } else {
            result.errors << QStringLiteral("Step %1 parameters must be an object.").arg(i + 1);
            continue;
        }

        result.steps << MacroStep{action, parameters};
    }

    result.ok = result.errors.isEmpty() && !result.steps.isEmpty();
    return result;
}

ScriptRunResult Scripting::run(const QByteArray& json, const MacroRecorder::Handler& handler)
{
    ScriptRunResult output;
    const ScriptParseResult parsed = parse(json);
    if (!parsed.ok) {
        output.error = parsed.errors.join(QStringLiteral("\n"));
        return output;
    }
    if (!handler) {
        output.error = QStringLiteral("No script action handler.");
        return output;
    }

    for (int i = 0; i < parsed.steps.size(); ++i) {
        const MacroStep& step = parsed.steps.at(i);
        QString error;
        bool stepOk = false;
        try {
            stepOk = handler(step.actionId, step.parameters, &error);
        } catch (const std::exception& exception) {
            error = QString::fromUtf8(exception.what());
        } catch (...) {
            error = QStringLiteral("Unknown script step failure.");
        }
        if (!stepOk) {
            output.failedStep = i;
            output.error = error.isEmpty()
                ? QStringLiteral("Step %1 failed.").arg(i + 1) : error;
            return output;
        }
    }
    output.ok = true;
    return output;
}

} // namespace cc
