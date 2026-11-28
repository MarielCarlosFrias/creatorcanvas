#include <QtTest>
#include <QTemporaryDir>
#include <QLabel>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/quickreferencedialog.h"

using namespace cc;

namespace {
// Nunca ":memory:": o QSettings grava um ficheiro real com locks.
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

class TestQuickReference final : public QObject
{
    Q_OBJECT

private slots:
    void showsShortcutsInAllLanguages()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        QuickReferenceDialog dlg(&i18n);
        QCOMPARE(dlg.windowTitle(), QStringLiteral("Quick Reference"));
        QString all;
        for (const QLabel* l : dlg.findChildren<QLabel*>())
            all += l->text() + QLatin1Char('\n');
        QVERIFY(all.contains(QStringLiteral("Ctrl+K")));
        QVERIFY(all.contains(QStringLiteral("Ctrl+Shift+E")));

        QVERIFY(i18n.setLanguage(QStringLiteral("pt-BR")));
        QVERIFY(dlg.windowTitle() != QStringLiteral("Quick Reference"));
        QString pt;
        for (const QLabel* l : dlg.findChildren<QLabel*>())
            pt += l->text() + QLatin1Char('\n');
        QVERIFY(pt.contains(QStringLiteral("Ctrl+K")));
        QVERIFY(!pt.contains(QStringLiteral("quickRef.")));
    }
};

QTEST_MAIN(TestQuickReference)
#include "test_quick_reference.moc"
