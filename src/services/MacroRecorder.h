#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>

#include <exception>
#include <functional>

namespace cc {

struct MacroStep {
    QString actionId;
    QVariantMap parameters;
};

class MacroRecorder final {
public:
    using Handler = std::function<bool(const QString& actionId,
                                       const QVariantMap& parameters,
                                       QString* error)>;

    bool start()
    {
        if (m_replaying)
            return false;
        clear();
        m_recording = true;
        return true;
    }

    bool stop()
    {
        if (!m_recording)
            return false;
        m_recording = false;
        return true;
    }

    void clear()
    {
        m_steps.clear();
    }

    bool record(const QString& actionId, const QVariantMap& parameters = {})
    {
        if (!m_recording || m_replaying || actionId.isEmpty())
            return false;
        if (actionId.startsWith(QStringLiteral("macro.")))
            return false;
        m_steps << MacroStep{actionId, parameters};
        return true;
    }

    bool replay(const Handler& handler, QString* error = nullptr, int* failedStep = nullptr)
    {
        if (!handler) {
            if (error)
                *error = QStringLiteral("No macro handler.");
            return false;
        }
        if (m_steps.isEmpty()) {
            if (error)
                *error = QStringLiteral("Macro is empty.");
            return false;
        }

        const QList<MacroStep> steps = m_steps;
        m_recording = false;
        m_replaying = true;
        for (int i = 0; i < steps.size(); ++i) {
            QString localError;
            QString* errorOut = error ? error : &localError;
            errorOut->clear();
            bool stepOk = false;
            try {
                stepOk = handler(steps.at(i).actionId, steps.at(i).parameters, errorOut);
            } catch (const std::exception& exception) {
                *errorOut = QString::fromUtf8(exception.what());
            } catch (...) {
                *errorOut = QStringLiteral("Unknown macro step failure.");
            }
            if (!stepOk) {
                if (failedStep)
                    *failedStep = i;
                if (error && error->isEmpty())
                    *error = QStringLiteral("Step %1 failed.").arg(i + 1);
                m_replaying = false;
                return false;
            }
        }
        m_replaying = false;
        return true;
    }

    bool isRecording() const { return m_recording; }
    bool isReplaying() const { return m_replaying; }
    int stepCount() const { return m_steps.size(); }
    QList<MacroStep> steps() const { return m_steps; }

private:
    bool m_recording = false;
    bool m_replaying = false;
    QList<MacroStep> m_steps;
};

} // namespace cc
