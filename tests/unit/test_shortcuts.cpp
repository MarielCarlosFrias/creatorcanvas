#include <QtTest>
#include <QTemporaryDir>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/actionmanager.h"

namespace {
// NUNCA SettingsService(":memory:"): o QSettings grava um FICHEIRO real com
// esse nome no directorio de trabalho (mais um .lock), o que suja a build e
// pode bloquear corridas seguintes num lock preso. Usa um tmp dir.
QString testSettingsFile()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("settings.ini"));
}
} // namespace

using namespace cc;

/// Duas acoes com o mesmo atalho fazem o Qt disparar as duas (ou nenhuma).
/// Este teste falha se um registo novo colidir com outro.
class TestShortcuts final : public QObject
{
    Q_OBJECT

private slots:
    void noDuplicateDefaultShortcuts()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);

        const QMap<QString, QKeySequence> all = actions.getAllShortcuts();
        QMap<QString, QStringList> byShortcut;
        for (auto it = all.cbegin(); it != all.cend(); ++it) {
            if (it.value().isEmpty())
                continue;
            byShortcut[it.value().toString(QKeySequence::PortableText)].append(it.key());
        }
        for (auto it = byShortcut.cbegin(); it != byShortcut.cend(); ++it) {
            if (it.value().size() > 1) {
                qWarning() << "Atalho duplicado" << it.key() << it.value();
                QFAIL("dois comandos partilham o mesmo atalho");
            }
        }
        // Ha atalhos por omissao registados (nao é um teste vazio).
        QVERIFY(!byShortcut.isEmpty());
    }

    void copyCanvasImageActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.copyCanvasImageAction);
        QCOMPARE(actions.copyCanvasImageAction->shortcut().toString(QKeySequence::PortableText),
                 QStringLiteral("Ctrl+Shift+C"));
        QCOMPARE(actions.actionId(actions.copyCanvasImageAction), QStringLiteral("edit.copyImage"));
        QVERIFY(!actions.copyCanvasImageAction->text().isEmpty());
    }

    void newFromClipboardActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.newFromClipboardAction);
        QCOMPARE(actions.newFromClipboardAction->shortcut().toString(QKeySequence::PortableText),
                 QStringLiteral("Ctrl+Shift+N"));
        QCOMPARE(actions.actionId(actions.newFromClipboardAction), QStringLiteral("file.newFromClipboard"));
        QVERIFY(!actions.newFromClipboardAction->text().isEmpty());
    }

    void revealInFolderActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.revealInFolderAction);
        QCOMPARE(actions.actionId(actions.revealInFolderAction), QStringLiteral("file.revealInFolder"));
        QVERIFY(!actions.revealInFolderAction->text().isEmpty());
    }

    void duplicateDocumentActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.duplicateDocumentAction);
        QCOMPARE(actions.actionId(actions.duplicateDocumentAction), QStringLiteral("file.duplicateDocument"));
        QVERIFY(!actions.duplicateDocumentAction->text().isEmpty());
    }

    void copyPathActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.copyPathAction);
        QCOMPARE(actions.actionId(actions.copyPathAction), QStringLiteral("file.copyPath"));
        QVERIFY(!actions.copyPathAction->text().isEmpty());
    }

    void zoomToSelectionActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.zoomToSelectionAction);
        QCOMPARE(actions.actionId(actions.zoomToSelectionAction), QStringLiteral("view.zoomToSelection"));
        QVERIFY(!actions.zoomToSelectionAction->text().isEmpty());
    }

    void documentTabActionsAreRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.newTabAction);
        QVERIFY(actions.openInNewTabAction);
        QVERIFY(actions.closeTabAction);
        QVERIFY(actions.nextTabAction);
        QVERIFY(actions.previousTabAction);
        QCOMPARE(actions.actionId(actions.newTabAction), QStringLiteral("window.newTab"));
        QCOMPARE(actions.actionId(actions.openInNewTabAction), QStringLiteral("window.openInNewTab"));
        QCOMPARE(actions.actionId(actions.closeTabAction), QStringLiteral("window.closeTab"));
        QCOMPARE(actions.actionId(actions.nextTabAction), QStringLiteral("window.nextTab"));
        QCOMPARE(actions.actionId(actions.previousTabAction), QStringLiteral("window.previousTab"));
        QCOMPARE(actions.newTabAction->shortcut().toString(QKeySequence::PortableText), QStringLiteral("Ctrl+Shift+T"));
        QCOMPARE(actions.closeTabAction->shortcut().toString(QKeySequence::PortableText), QStringLiteral("Ctrl+W"));
        QVERIFY(actions.closeOtherTabsAction);
        QVERIFY(actions.closeAllTabsAction);
        QCOMPARE(actions.actionId(actions.closeOtherTabsAction), QStringLiteral("window.closeOtherTabs"));
        QCOMPARE(actions.actionId(actions.closeAllTabsAction), QStringLiteral("window.closeAllTabs"));
    }

    void centerOnCanvasActionIsRegistered()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.centerOnCanvasAction);
        QCOMPARE(actions.actionId(actions.centerOnCanvasAction), QStringLiteral("layer.centerOnCanvas"));
        QVERIFY(!actions.centerOnCanvasAction->text().isEmpty());
    }

    void packBrowserShortcutIsNotTheToolsBarOne()
    {
        SettingsService settings(testSettingsFile());
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        ActionManager actions;
        actions.createActions(&i18n);
        QVERIFY(actions.backgroundsAction);
        QVERIFY(actions.toggleToolsBarAction);
        QVERIFY(actions.backgroundsAction->shortcut()
                != actions.toggleToolsBarAction->shortcut());
    }
};

QTEST_MAIN(TestShortcuts)
#include "test_shortcuts.moc"
