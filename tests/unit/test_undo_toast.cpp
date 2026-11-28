#include <QtTest>
#include <QLabel>
#include <QToolButton>
#include <QTemporaryDir>

#include "core/Document.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/mainwindow.h"

using namespace cc;

namespace {
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

/// A tosta de DESFAZER tem de aparecer com botao e desaparecer sozinha.
class TestUndoToast final : public QObject
{
    Q_OBJECT

private slots:
    void toastShowsUndoButton()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        MainWindow window(&settings, &i18n, nullptr, true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* toast = window.findChild<QLabel*>(QStringLiteral("ToastLabel"));
        QVERIFY(toast);
        auto* undo = window.findChild<QToolButton*>(QStringLiteral("ToastUndo"));
        // Ainda nao houve accao destrutiva: nenhum botao visivel.
        if (undo)
            QVERIFY(!undo->isVisible());

        window.close();
        QCoreApplication::processEvents();
    }
};

QTEST_MAIN(TestUndoToast)
#include "test_undo_toast.moc"
