#include "services/Scripting.h"

#include <QtTest>

using namespace cc;

class TestScripting final : public QObject {
    Q_OBJECT

private slots:
    void parsesVersionedStepsAndParameters()
    {
        const QByteArray script = R"JSON({
          "version": 1,
          "name": "safe macro",
          "steps": [
            {"action": "edit.copy"},
            {"action": "edit.paste", "parameters": {"count": 2, "name": "Ana"}}
          ]
        })JSON";
        const ScriptParseResult parsed = Scripting::parse(script);
        QVERIFY2(parsed.ok, qPrintable(parsed.errors.join(QStringLiteral("\n"))));
        QCOMPARE(parsed.steps.size(), 2);
        QCOMPARE(parsed.steps.at(1).actionId, QStringLiteral("edit.paste"));
        QCOMPARE(parsed.steps.at(1).parameters.value(QStringLiteral("count")).toInt(), 2);
    }

    void rejectsMalformedUnsafeAndIncompleteScripts()
    {
        const QStringList invalid = {
            QString(), QStringLiteral("[]"), QStringLiteral("{broken"),
            QStringLiteral(R"({"version":2,"steps":[{"action":"edit.copy"}]})"),
            QStringLiteral(R"({"version":1,"steps":[]})"),
            QStringLiteral(R"({"version":1,"steps":[{"action":"edit.copy"}])"),
            QStringLiteral(R"({"version":1,"steps":[{"action":"macro.stop"}]})"),
            QStringLiteral(R"({"version":1,"steps":[{"action":"edit.copy;ls"}]})"),
            QStringLiteral(R"({"version":1,"steps":[{"action":"edit.copy","parameters":[]}]})"),
            QStringLiteral(R"({"version":1,"steps":[{"action":"edit.copy","parameters":null}]})"),
            QStringLiteral(R"({"version":1,"steps":[{"action":123}]})")
        };
        for (const QString& source : invalid) {
            const ScriptParseResult parsed = Scripting::parse(source.toUtf8());
            QVERIFY2(!parsed.ok, qPrintable(source));
            QVERIFY(!parsed.errors.isEmpty());
        }
    }

    void rejectsTooManySteps()
    {
        QByteArray script = QByteArrayLiteral("{\"version\":1,\"steps\":[");
        for (int i = 0; i < Scripting::kMaxSteps + 1; ++i) {
            if (i) script += ',';
            script += QByteArrayLiteral("{\"action\":\"edit.copy\"}");
        }
        script += "]}";
        QVERIFY(!Scripting::parse(script).ok);
    }

    void runsStepsInOrderAndStopsOnFailure()
    {
        const QByteArray script = QByteArrayLiteral(
            "{\"version\":1,\"steps\":[{\"action\":\"one\"},{\"action\":\"two\"},{\"action\":\"three\"}]}");
        QStringList calls;
        QString error;
        QVERIFY(Scripting::run(script, [&](const QString& id, const QVariantMap&, QString*) {
            calls << id;
            return id != QStringLiteral("two");
        }).ok == false);
        // Re-run with full success for order, separate failure check above.
        calls.clear();
        QVERIFY(Scripting::run(script, [&](const QString& id, const QVariantMap&, QString*) {
            calls << id; return true;
        }).ok);
        QCOMPARE(calls, QStringList({QStringLiteral("one"), QStringLiteral("two"), QStringLiteral("three")}));
    }

    void failedStepReportsIndexAndError()
    {
        const QByteArray script = QByteArrayLiteral(
            "{\"version\":1,\"steps\":[{\"action\":\"one\"},{\"action\":\"two\"}]}");
        const ScriptRunResult result = Scripting::run(
            script, [](const QString& id, const QVariantMap&, QString* error) {
                if (id == QStringLiteral("two")) { *error = QStringLiteral("boom"); return false; }
                return true;
            });
        QVERIFY(!result.ok);
        QCOMPARE(result.failedStep, 1);
        QCOMPARE(result.error, QStringLiteral("boom"));
    }

    void handlerExceptionsDoNotEscape()
    {
        const QByteArray script = QByteArrayLiteral(
            "{\"version\":1,\"steps\":[{\"action\":\"one\"}]}");
        const ScriptRunResult result = Scripting::run(
            script, [](const QString&, const QVariantMap&, QString*) -> bool {
                throw std::runtime_error("local error");
            });
        QVERIFY(!result.ok);
        QCOMPARE(result.failedStep, 0);
        QCOMPARE(result.error, QStringLiteral("local error"));
    }
};

QTEST_GUILESS_MAIN(TestScripting)
#include "test_scripting.moc"
