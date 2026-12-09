#include "ui/datamergedialog.h"

#include <QtTest>

using namespace cc;

class TestDataMergeDialog final : public QObject {
    Q_OBJECT

private slots:
    void rendersOneOutputPerRecord()
    {
        DataMergeDialog dialog;
        dialog.setTemplateText(QStringLiteral("Hello {{name}} — {{note}}"));
        dialog.setCsvText(QStringLiteral("name,note\n\"Ana\",\"hello, world\"\n\"Bob\",\"\"\"hi\"\"\""));
        dialog.renderMerge();
        QVERIFY(dialog.lastMergeOk());
        QCOMPARE(dialog.mergedOutput(),
                 QStringLiteral("Hello Ana — hello, world\n\nHello Bob — \"hi\""));
        QVERIFY(dialog.statusText().contains(QStringLiteral("2")));
    }

    void showsValidationErrorsWithoutPartialOutput()
    {
        DataMergeDialog dialog;
        dialog.setTemplateText(QStringLiteral("{{name}} {{unknown}}"));
        dialog.setCsvText(QStringLiteral("name\nAna\nBob\n"));
        dialog.renderMerge();
        QVERIFY(!dialog.lastMergeOk());
        QVERIFY(dialog.mergedOutput().isEmpty());
        QVERIFY(dialog.statusText().contains(QStringLiteral("Record 1")));
        QVERIFY(dialog.statusText().contains(QStringLiteral("Record 2")));
    }

    void clearResetsState()
    {
        DataMergeDialog dialog;
        dialog.setTemplateText(QStringLiteral("{{name}}"));
        dialog.setCsvText(QStringLiteral("name\nAna"));
        dialog.renderMerge();
        QVERIFY(dialog.lastMergeOk());
        dialog.clear();
        QVERIFY(dialog.mergedOutput().isEmpty());
        QVERIFY(!dialog.lastMergeOk());
    }
};

QTEST_MAIN(TestDataMergeDialog)
#include "test_data_merge_dialog.moc"
