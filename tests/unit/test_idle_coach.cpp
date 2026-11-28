#include <QtTest>
#include <QTemporaryDir>

#include "core/Document.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/idlecoach.h"

using namespace cc;

namespace {
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

class TestIdleCoach final : public QObject
{
    Q_OBJECT

private slots:
    void hintDependsOnDocumentState()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        Document emptyDoc(800, 600);
        IdleCoach coach(&emptyDoc, &i18n, nullptr);
        QSignalSpy spy(&coach, &IdleCoach::hint);
        coach.showNow();
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.first().first().toString().contains(QStringLiteral("Drag an image")));

        // Com camadas: dica diferente.
        Document working(800, 600);
        auto text = std::make_unique<TextLayer>();
        working.addLayer(std::move(text));
        coach.setDocument(&working);
        coach.poke();
        coach.showNow();
        QCOMPARE(spy.count(), 2);
        QVERIFY(spy.last().first().toString().contains(QStringLiteral("Ctrl+K")));
    }

    void hintFiresOnceUntilPoked()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        Document doc(800, 600);
        IdleCoach coach(&doc, &i18n, nullptr);
        QSignalSpy spy(&coach, &IdleCoach::hint);
        coach.showNow();
        coach.showNow();
        QCOMPARE(spy.count(), 1); // nao repete
        coach.poke();
        coach.showNow();
        QCOMPARE(spy.count(), 2); // apos interaccao, volta a mostrar
    }
};

QTEST_MAIN(TestIdleCoach)
#include "test_idle_coach.moc"
