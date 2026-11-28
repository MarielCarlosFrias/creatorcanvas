#include <QtTest>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QWidget>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/actionmanager.h"
#include "ui/commandpalette.h"

using namespace cc;

namespace {
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

class TestPaletteDetail final : public QObject
{
    Q_OBJECT

private slots:
    void detailExplainsSelectedCommand()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);

        QWidget host;
        CommandPalette palette(&actions, &i18n, &host);
        palette.show();
        auto* query = palette.findChild<QLineEdit*>();
        auto* detail = palette.findChild<QLabel*>(QStringLiteral("PaletteDetail"));
        QVERIFY(query && detail);

        // Pesquisar um comando com tooltip conhecido.
        query->setText(QStringLiteral("duplicate"));
        auto* list = palette.findChild<QListWidget*>();
        QVERIFY(list && list->count() >= 1);
        QVERIFY(!detail->text().isEmpty());

        // Sem selecção (pesquisa sem resultados) a linha fica vazia.
        query->setText(QStringLiteral("zzz nada"));
        QCOMPARE(list->count(), 0);
        QVERIFY(detail->text().isEmpty());
    }
};

QTEST_MAIN(TestPaletteDetail)
#include "test_palette_detail.moc"
