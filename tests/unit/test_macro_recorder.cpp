#include "services/MacroRecorder.h"

#include <QtTest>

using namespace cc;

class TestMacroRecorder final : public QObject {
    Q_OBJECT

private slots:
    void recordsAndReplaysStepsInOrderWithParameters()
    {
        MacroRecorder recorder;
        QVERIFY(recorder.start());
        QVERIFY(recorder.record(QStringLiteral("edit.copy"), {{QStringLiteral("x"), 1}}));
        QVERIFY(!recorder.record(QStringLiteral("macro.stop")));
        QVERIFY(recorder.record(QStringLiteral("edit.paste"), {{QStringLiteral("x"), 2}}));
        QVERIFY(recorder.stop());
        QCOMPARE(recorder.stepCount(), 2);

        QStringList calls;
        QVariantMap lastParams;
        QString error;
        QVERIFY(recorder.replay([&](const QString& id, const QVariantMap& params, QString*) {
            calls << id;
            lastParams = params;
            return true;
        }, &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(calls, QStringList({QStringLiteral("edit.copy"), QStringLiteral("edit.paste")}));
        QCOMPARE(lastParams.value(QStringLiteral("x")).toInt(), 2);
        QVERIFY(!recorder.isReplaying());
        QVERIFY(!recorder.isRecording());
        QCOMPARE(recorder.stepCount(), 2); // replay does not append
    }

    void rejectsEmptyAndInvalidSteps()
    {
        MacroRecorder recorder;
        QString error;
        QVERIFY(!recorder.replay([](const QString&, const QVariantMap&, QString*) { return true; }, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(recorder.start());
        QVERIFY(!recorder.record(QString()));
        QVERIFY(!recorder.record(QStringLiteral("macro.clear")));
        QVERIFY(recorder.stop());
        QVERIFY(!recorder.replay({}, &error));
    }

    void stopsOnFailureAndReportsStep()
    {
        MacroRecorder recorder;
        QVERIFY(recorder.start());
        QVERIFY(recorder.record(QStringLiteral("one")));
        QVERIFY(recorder.record(QStringLiteral("two")));
        QVERIFY(recorder.record(QStringLiteral("three")));
        QVERIFY(recorder.stop());

        int failedStep = -1;
        QString error;
        QStringList calls;
        QVERIFY(!recorder.replay([&](const QString& id, const QVariantMap&, QString* errorOut) {
            calls << id;
            if (id == QStringLiteral("two")) {
                *errorOut = QStringLiteral("boom");
                return false;
            }
            return true;
        }, &error, &failedStep));
        QCOMPARE(failedStep, 1);
        QCOMPARE(error, QStringLiteral("boom"));
        QCOMPARE(calls, QStringList({QStringLiteral("one"), QStringLiteral("two")}));
        QVERIFY(!recorder.isReplaying());
    }

    void cannotRecordOrResetWhileReplaying()
    {
        MacroRecorder recorder;
        QVERIFY(recorder.start());
        QVERIFY(recorder.record(QStringLiteral("edit.copy")));
        QVERIFY(recorder.stop());

        bool checked = false;
        bool recorded = true;
        bool restarted = true;
        QVERIFY(recorder.replay([&](const QString&, const QVariantMap&, QString*) {
            checked = true;
            recorded = recorder.record(QStringLiteral("edit.paste"));
            restarted = recorder.start();
            return true;
        }));
        QVERIFY(checked);
        QVERIFY(!recorded);
        QVERIFY(!restarted);
    }

    void clearAndRestartResetSteps()
    {
        MacroRecorder recorder;
        QVERIFY(recorder.start());
        QVERIFY(recorder.record(QStringLiteral("one")));
        QVERIFY(recorder.stop());
        recorder.clear();
        QCOMPARE(recorder.stepCount(), 0);
        QVERIFY(recorder.start()); // start clears previous steps as well
        QCOMPARE(recorder.stepCount(), 0);
    }
};

QTEST_GUILESS_MAIN(TestMacroRecorder)
#include "test_macro_recorder.moc"
