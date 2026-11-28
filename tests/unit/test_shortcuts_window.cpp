#include <QtTest>
#include <QTemporaryDir>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/mainwindow.h"
#include "ui/shortcutdialog.h"

using namespace cc;

namespace {
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

/// A janela de atalhos e de consulta: abre sem bloquear o editor.
class TestShortcutsWindow final : public QObject
{
    Q_OBJECT

private slots:
    void opensNonModal()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // Pela accao do menu (caminho real do utilizador).
        QAction* shortcuts = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action->text().contains(QStringLiteral("Atalhos"), Qt::CaseInsensitive)
                || action->text().contains(QStringLiteral("Shortcuts"), Qt::CaseInsensitive)) {
                shortcuts = action;
                break;
            }
        }
        if (shortcuts) {
            shortcuts->trigger();
            QCoreApplication::processEvents();
            auto* dlg = window.findChild<ShortcutDialog*>();
            QVERIFY(dlg);
            QVERIFY(!dlg->isModal());
            QVERIFY(dlg->isVisible());
        }
        window.close();
        QCoreApplication::processEvents();
    }
};

QTEST_MAIN(TestShortcutsWindow)
#include "test_shortcuts_window.moc"
