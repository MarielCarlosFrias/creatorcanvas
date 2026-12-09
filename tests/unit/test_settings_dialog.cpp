#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/darktheme.h"
#include "ui/settingsdialog.h"

#include <cmath>

using namespace cc;

namespace {
double relativeLuminance(const QColor& color)
{
    const auto linear = [](qreal channel) {
        return channel <= 0.04045
            ? channel / 12.92
            : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF())
        + 0.7152 * linear(color.greenF())
        + 0.0722 * linear(color.blueF());
}

double contrastRatio(const QLabel* label)
{
    const double text = relativeLuminance(
        label->palette().color(QPalette::WindowText));
    const double background = relativeLuminance(
        label->palette().color(QPalette::Window));
    return (qMax(text, background) + 0.05) / (qMin(text, background) + 0.05);
}
} // namespace

class TestSettingsDialog final : public QObject
{
    Q_OBJECT

private slots:
    void appliesWithoutClosingAndCancelOnlyDiscardsPending()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());

        SettingsDialog dialog(&i18n, &settings);
        QVERIFY(!dialog.isModal());
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        auto* autosave = dialog.findChild<QComboBox*>(
            QStringLiteral("SettingsAutosave"));
        auto* apply = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsApplyButton"));
        auto* reset = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsResetButton"));
        auto* cancel = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsCancelButton"));
        QVERIFY(autosave && apply && reset && cancel);
        QVERIFY(!apply->isEnabled());
        QVERIFY(!reset->isEnabled());

        autosave->setCurrentIndex(autosave->findData(10));
        QVERIFY(apply->isEnabled());
        QVERIFY(reset->isEnabled());
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(settings.autosaveIntervalMinutes(), 10);
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(dialog.isVisible());
        QVERIFY(!apply->isEnabled());
        QVERIFY(!reset->isEnabled());

        // Depois de Aplicar, uma edição nova ainda pode ser cancelada sem
        // perder o valor que já tinha sido gravado.
        autosave->setCurrentIndex(autosave->findData(1));
        QTest::mouseClick(cancel, Qt::LeftButton);
        QCOMPARE(settings.autosaveIntervalMinutes(), 10);
        QVERIFY(!dialog.isVisible());

        // Reabrir a mesma instância também não pode recuperar o rascunho.
        dialog.show();
        QCOMPARE(autosave->currentData().toInt(), 10);
        dialog.close();
    }

    void resetRestoresLastAppliedValues()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setAutosaveIntervalMinutes(5);
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);

        auto* autosave = dialog.findChild<QComboBox*>(
            QStringLiteral("SettingsAutosave"));
        auto* advanced = dialog.findChild<QCheckBox*>(
            QStringLiteral("SettingsAdvancedMode"));
        auto* apply = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsApplyButton"));
        auto* reset = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsResetButton"));
        QVERIFY(autosave && advanced && apply && reset);

        autosave->setCurrentIndex(autosave->findData(1));
        advanced->setChecked(true);
        QVERIFY(apply->isEnabled());
        QTest::mouseClick(reset, Qt::LeftButton);
        QCOMPARE(autosave->currentData().toInt(), 5);
        QVERIFY(!advanced->isChecked());
        QCOMPARE(settings.autosaveIntervalMinutes(), 5);
        QVERIFY(!settings.advancedModeEnabled());
        QVERIFY(!apply->isEnabled());
    }

    void okAppliesAndCloses()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        dialog.show();

        auto* autosave = dialog.findChild<QComboBox*>(
            QStringLiteral("SettingsAutosave"));
        auto* ok = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsOkButton"));
        QVERIFY(autosave && ok);
        autosave->setCurrentIndex(autosave->findData(1));
        QTest::mouseClick(ok, Qt::LeftButton);
        QCOMPARE(settings.autosaveIntervalMinutes(), 1);
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(!dialog.isVisible());
    }

    void externalChangesAreNotOverwrittenByUnrelatedDraft()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        auto* autosave = dialog.findChild<QComboBox*>(QStringLiteral("SettingsAutosave"));
        auto* grid = dialog.findChild<QCheckBox*>(QStringLiteral("SettingsShowGrid"));
        auto* apply = dialog.findChild<QPushButton*>(QStringLiteral("SettingsApplyButton"));
        QVERIFY(autosave && grid && apply);

        autosave->setCurrentIndex(autosave->findData(10));
        QVERIFY(apply->isEnabled());
        // Simula View > Grid enquanto existe um rascunho de outra opção.
        settings.setShowGridByDefault(true);
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(settings.autosaveIntervalMinutes(), 10);
        QVERIFY(settings.showGridByDefault());
        QVERIFY(grid->isChecked());
        QVERIFY(!apply->isEnabled());
    }

    void cleanDialogTracksExternalChanges()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        auto* snap = dialog.findChild<QCheckBox*>(QStringLiteral("SettingsSnapToGrid"));
        auto* apply = dialog.findChild<QPushButton*>(QStringLiteral("SettingsApplyButton"));
        QVERIFY(snap && apply && !snap->isChecked());
        settings.setSnapToGridByDefault(true);
        QVERIFY(snap->isChecked());
        QVERIFY(!apply->isEnabled());
    }

    void labelsProvideAccessibleFieldNames()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);

        const auto verify = [&dialog] {
            const QList<QWidget*> fields = {
                dialog.findChild<QComboBox*>(QStringLiteral("SettingsLanguage")),
                dialog.findChild<QComboBox*>(QStringLiteral("SettingsAutosave")),
                dialog.findChild<QComboBox*>(QStringLiteral("SettingsHistoryLimit")),
                dialog.findChild<QComboBox*>(QStringLiteral("SettingsHistoryMemory"))
            };
            for (QWidget* field : fields) {
                QVERIFY(field);
                auto* form = qobject_cast<QFormLayout*>(field->parentWidget()->layout());
                QVERIFY(form);
                auto* label = qobject_cast<QLabel*>(form->labelForField(field));
                QVERIFY(label);
                QCOMPARE(label->buddy(), field);
                QVERIFY(!label->text().isEmpty());
                QCOMPARE(field->accessibleName(), label->text());
            }
            const auto gpuUnavailable = dialog.findChildren<QCheckBox*>();
            QVERIFY(!gpuUnavailable.isEmpty());
            // O GPU é o único checkbox desativado e tem label própria.
            QCheckBox* gpuField = nullptr;
            for (QCheckBox* box : gpuUnavailable)
                if (!box->isEnabled())
                    gpuField = box;
            QVERIFY(gpuField);
            auto* form = qobject_cast<QFormLayout*>(gpuField->parentWidget()->layout());
            QVERIFY(form);
            auto* label = qobject_cast<QLabel*>(form->labelForField(gpuField));
            QVERIFY(label);
            QCOMPARE(label->buddy(), gpuField);
            QCOMPARE(gpuField->accessibleName(), label->text());
            QVERIFY(!gpuField->accessibleDescription().isEmpty());
        };

        verify();
        QVERIFY(i18n.setLanguage(QStringLiteral("pt-BR")));
        verify();
    }

    void hintsHaveReadableContrastInBothThemes()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        auto* preview = dialog.findChild<QLabel*>(QStringLiteral("SettingsPreviewHint"));
        auto* gpuHint = dialog.findChild<QLabel*>(QStringLiteral("SettingsGpuHint"));
        QVERIFY(preview && gpuHint);
        for (QLabel* hint : {preview, gpuHint}) {
            QVERIFY(!hint->styleSheet().contains(QStringLiteral("color:")));
            applyTheme(*qApp, true);
            QVERIFY2(contrastRatio(hint) >= 4.5, "dark theme hint contrast");
            applyTheme(*qApp, false);
            QCoreApplication::processEvents();
            QVERIFY2(contrastRatio(hint) >= 4.5, "light theme hint contrast");
        }
        applyTheme(*qApp, true);
    }

    void customPersistedValuesRemainSelectable()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setAutosaveIntervalMinutes(30);
        settings.setHistoryLimit(1000);
        settings.setHistoryMemoryBudgetMb(768);
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);

        auto* autosave = dialog.findChild<QComboBox*>(QStringLiteral("SettingsAutosave"));
        auto* history = dialog.findChild<QComboBox*>(QStringLiteral("SettingsHistoryLimit"));
        auto* memory = dialog.findChild<QComboBox*>(QStringLiteral("SettingsHistoryMemory"));
        auto* apply = dialog.findChild<QPushButton*>(QStringLiteral("SettingsApplyButton"));
        QVERIFY(autosave && history && memory && apply);
        QCOMPARE(autosave->currentData().toInt(), 30);
        QCOMPARE(history->currentData().toInt(), 1000);
        QCOMPARE(memory->currentData().toInt(), 768);
        QVERIFY(!apply->isEnabled());
        QCOMPARE(autosave->count(), 5);

        settings.setAutosaveIntervalMinutes(45);
        QCOMPARE(autosave->count(), 5);
        QCOMPARE(autosave->currentData().toInt(), 45);
        QVERIFY(autosave->findData(30) < 0);
        settings.setAutosaveIntervalMinutes(60);
        QCOMPARE(autosave->count(), 5);
        QCOMPARE(autosave->currentData().toInt(), 60);
        QVERIFY(autosave->findData(45) < 0);
        settings.setAutosaveIntervalMinutes(5);
        QCOMPARE(autosave->count(), 4);
        QCOMPARE(autosave->currentData().toInt(), 5);
        QVERIFY(autosave->findData(60) < 0);
    }

    void applyingDoesNotClearUnavailableGpuPreference()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setGpuAccelerationEnabled(true);
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        auto* autosave = dialog.findChild<QComboBox*>(
            QStringLiteral("SettingsAutosave"));
        auto* apply = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsApplyButton"));
        QVERIFY(autosave && apply);
        autosave->setCurrentIndex(autosave->findData(1));
        QTest::mouseClick(apply, Qt::LeftButton);
        QVERIFY(settings.gpuAccelerationEnabled());
    }

    void languageCanBePreviewedWithoutClosing()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        SettingsDialog dialog(&i18n, &settings);
        dialog.show();

        auto* language = dialog.findChild<QComboBox*>(
            QStringLiteral("SettingsLanguage"));
        auto* apply = dialog.findChild<QPushButton*>(
            QStringLiteral("SettingsApplyButton"));
        QVERIFY(language && apply);
        const int portuguese = language->findData(QStringLiteral("pt-BR"));
        QVERIFY(portuguese >= 0);
        language->setCurrentIndex(portuguese);
        QTest::mouseClick(apply, Qt::LeftButton);
        QCOMPARE(i18n.currentLanguage(), QStringLiteral("pt-BR"));
        QCOMPARE(settings.language(), QStringLiteral("pt-BR"));
        QVERIFY(dialog.isVisible());
        QCOMPARE(apply->text(), QStringLiteral("Aplicar"));
    }
};

QTEST_MAIN(TestSettingsDialog)
#include "test_settings_dialog.moc"
