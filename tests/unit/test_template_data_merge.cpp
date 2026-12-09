#include "services/DataMerge.h"
#include "services/TemplateVariables.h"

#include <QtTest>

using namespace cc;

class TestTemplateDataMerge final : public QObject {
    Q_OBJECT

private slots:
    void rendersSimpleAndTrimmedNames()
    {
        const TemplateRenderResult result = renderTemplate(
            QStringLiteral("Olá {{ name }}, {{name}}! {{org}}"),
            {{QStringLiteral("name"), QStringLiteral("Ana")},
             {QStringLiteral("org"), QStringLiteral("CreatorCanvas")}});
        QVERIFY(result.ok);
        QCOMPARE(result.output, QStringLiteral("Olá Ana, Ana! CreatorCanvas"));
        QCOMPARE(result.variables, QStringList({QStringLiteral("name"), QStringLiteral("org")}));
        QVERIFY(result.missing.isEmpty());
    }

    void preservesOrReportsMissingValues()
    {
        const QMap<QString, QString> values{{QStringLiteral("name"), QStringLiteral("Ana")}};
        const QString templ = QStringLiteral("{{name}} {{missing}} {{missing}}");

        const TemplateRenderResult optional = renderTemplate(templ, values, false);
        QVERIFY(optional.ok);
        QCOMPARE(optional.output, QStringLiteral("Ana {{missing}} {{missing}}"));
        QCOMPARE(optional.missing, QStringList({QStringLiteral("missing")}));

        const TemplateRenderResult strict = renderTemplate(templ, values, true);
        QVERIFY(!strict.ok);
        QCOMPARE(strict.missing, QStringList({QStringLiteral("missing")}));
        QVERIFY(!strict.errors.isEmpty());
    }

    void replacementIsNotRecursivelyExpanded()
    {
        const TemplateRenderResult result = renderTemplate(
            QStringLiteral("{{name}}"),
            {{QStringLiteral("name"), QStringLiteral("{{other}}")},
             {QStringLiteral("other"), QStringLiteral("wrong")}});
        QVERIFY(result.ok);
        QCOMPARE(result.output, QStringLiteral("{{other}}"));
    }

    void acceptsProvidedEmptyValues()
    {
        const TemplateRenderResult result = renderTemplate(
            QStringLiteral("A{{name}}B"),
            {{QStringLiteral("name"), QString()}}, true);
        QVERIFY(result.ok);
        QCOMPARE(result.output, QStringLiteral("AB"));
    }

    void rejectsInvalidPlaceholderSyntax()
    {
        const QStringList invalid = {
            QStringLiteral("{{}}"),
            QStringLiteral("{{ }}"),
            QStringLiteral("{{1name}}"),
            QStringLiteral("{{na me}}"),
            QStringLiteral("{{name!}}"),
            QStringLiteral("{{name"),
            QStringLiteral("{{name}} {{other"),
            QStringLiteral("{{na{{me}}}}")
        };
        for (const QString& templ : invalid) {
            const TemplateRenderResult result = renderTemplate(templ, {});
            QVERIFY2(!result.ok, qPrintable(templ));
            QVERIFY(!result.errors.isEmpty());
            QCOMPARE(result.output, templ);
        }
    }

    void exposesDiscoveredVariableNames()
    {
        QCOMPARE(templateVariables(QStringLiteral("{{z}} {{ a }} {{z}} {{b.c-d_e}}")),
                 QStringList({QStringLiteral("a"), QStringLiteral("b.c-d_e"),
                              QStringLiteral("z")}));
    }

    void parsesRfc4180QuotingAndEmbeddedNewlines()
    {
        QByteArray csv = QByteArray("\xEF\xBB\xBF") + QByteArray(
            "name,note,city\r\n"
            "\"Ana\",\"hello, world\",\"Lisboa\"\r\n"
            "\"Bob\",\"He said \"\"hi\"\"\nagain\",\"Porto\"\n"
            "\n"
            "\"Clara\",\"\",\"\"\r\n"
            "\"Zoë\",\"x\ry\",\"Braga\"\r");
        const CsvTable table = parseCsv(QString::fromUtf8(csv));
        QVERIFY2(table.ok, qPrintable(table.errors.join(QStringLiteral("\n"))));
        QCOMPARE(table.headers, QStringList({QStringLiteral("name"), QStringLiteral("note"),
                                             QStringLiteral("city")}));
        QCOMPARE(table.rows.size(), 4);
        QCOMPARE(table.rows.at(0).at(1), QStringLiteral("hello, world"));
        QCOMPARE(table.rows.at(1).at(1), QStringLiteral("He said \"hi\"\nagain"));
        QCOMPARE(table.rows.at(2).at(1), QString());
        QCOMPARE(table.rows.at(2).at(2), QString());
        QCOMPARE(table.rows.at(3).at(0), QStringLiteral("Zoë"));
        QCOMPARE(table.rows.at(3).at(1), QStringLiteral("x\ry"));
    }

    void mergesOneRenderedDocumentPerRecord()
    {
        const QByteArray csv =
            QByteArray("name,note\r\n"
                       "\"Ana\",\"hello, world\"\r\n"
                       "\"Bob\",\"He said \"\"hi\"\"\"\r\n"
                       "\"Clara\",\"\"\r\n");
        const DataMergeResult result = mergeCsv(
            QStringLiteral("Olá {{name}} — {{note}}"), csv);
        QVERIFY2(result.ok, qPrintable(result.errors.join(QStringLiteral("\n"))));
        QCOMPARE(result.outputs.size(), 3);
        QCOMPARE(result.outputs.at(0), QStringLiteral("Olá Ana — hello, world"));
        QCOMPARE(result.outputs.at(1), QStringLiteral("Olá Bob — He said \"hi\""));
        QCOMPARE(result.outputs.at(2), QStringLiteral("Olá Clara — "));
    }

    void handlesTrailingCommasAndBlankPhysicalLines()
    {
        const CsvTable table = parseCsv(QStringLiteral("a,b\n\n1,\n\n2,x\n"));
        QVERIFY2(table.ok, qPrintable(table.errors.join(QStringLiteral("\n"))));
        QCOMPARE(table.rows.size(), 2);
        QCOMPARE(table.rows.at(0), QStringList({QStringLiteral("1"), QString()}));
        QCOMPARE(table.rows.at(1), QStringList({QStringLiteral("2"), QStringLiteral("x")}));
    }

    void reportsHeaderProblems()
    {
        const QStringList invalid = {
            QStringLiteral("a,a\n1,2"),
            QStringLiteral("a,\n1,2"),
            QStringLiteral(",a\n1,2"),
            QStringLiteral("a,b\n1,2\n3"),
            QStringLiteral("a,b\n1,2,3"),
            QStringLiteral("a,b\n1\"x,2")
        };
        for (const QString& csv : invalid) {
            const CsvTable table = parseCsv(csv);
            QVERIFY2(!table.ok, qPrintable(csv));
            QVERIFY(!table.errors.isEmpty());
        }
    }

    void reportsMalformedQuoting()
    {
        const QStringList invalid = {
            QStringLiteral("a,b\n\"x,1"),
            QStringLiteral("a,b\n\"x\"y,1"),
            QStringLiteral("a,b\n\"x\" \"y\",1")
        };
        for (const QString& csv : invalid) {
            const CsvTable table = parseCsv(csv);
            QVERIFY2(!table.ok, qPrintable(csv));
            QVERIFY(!table.errors.isEmpty());
        }
    }

    void reportsUnknownAndMissingValuesWithRecordNumbers()
    {
        const CsvTable table;
        Q_UNUSED(table);
        const QByteArray csv = QByteArray("name\nAna\nBob\n");
        const DataMergeResult result = mergeCsv(
            QStringLiteral("{{name}} {{unknown}}"), csv, true);
        QVERIFY(!result.ok);
        QVERIFY(result.errors.size() >= 2);
        QVERIFY(result.errors.join(QStringLiteral("\n")).contains(QStringLiteral("Record 1")));
        QVERIFY(result.errors.join(QStringLiteral("\n")).contains(QStringLiteral("Record 2")));
    }

    void headerOnlyProducesNoOutputs()
    {
        const DataMergeResult result = mergeCsv(QStringLiteral("{{name}}"),
                                                QByteArray("name\n"), true);
        QVERIFY(result.ok);
        QVERIFY(result.outputs.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTemplateDataMerge)
#include "test_template_data_merge.moc"
