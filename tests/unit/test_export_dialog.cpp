#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>

#include "ui/exportdialog.h"
#include "core/Document.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"

using namespace cc;

class TestExportDialog : public QObject
{
    Q_OBJECT

private slots:
    void testPresetsAndChipsSynchronization()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        Document doc(1920, 1080, 96);
        ExportDialog dlg(&doc, &i18n);

        // Inicialmente deve estar no preset original (escala 1.0)
        ExportSettings initialSettings = dlg.settings();
        QCOMPARE(initialSettings.scale, 1.0);

        // Aplica preset Instagram Post (1080x1080)
        dlg.applyPresetById(QStringLiteral("ig_post"));
        ExportSettings igSettings = dlg.settings();
        QCOMPARE(igSettings.format, QStringLiteral("jpeg"));
        QCOMPARE(igSettings.quality, 90);
        // 1080 / 1920 = 0.5625
        QVERIFY(qAbs(igSettings.scale - (1080.0 / 1920.0)) < 0.05);

        // Aplica preset YouTube Thumbnail (1280x720)
        dlg.applyPresetById(QStringLiteral("yt_thumb"));
        ExportSettings ytSettings = dlg.settings();
        QCOMPARE(ytSettings.format, QStringLiteral("jpeg"));
        QCOMPARE(ytSettings.quality, 92);
        // 1280 / 1920 = ~0.666
        QVERIFY(qAbs(ytSettings.scale - (1280.0 / 1920.0)) < 0.05);

        // Aplica preset Story (1080x1920)
        dlg.applyPresetById(QStringLiteral("story"));
        ExportSettings storySettings = dlg.settings();
        QCOMPARE(storySettings.format, QStringLiteral("png"));
        QVERIFY(qAbs(storySettings.scale - (1080.0 / 1920.0)) < 0.05);

        // Restaura preset Original (100%)
        dlg.applyPresetById(QStringLiteral("original"));
        ExportSettings restoredSettings = dlg.settings();
        QCOMPARE(restoredSettings.scale, 1.0);
    }

    void testTransparencyFollowsFormat()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        Document doc(640, 480, 96);
        ExportDialog dlg(&doc, &i18n);

        // PNG (initial): transparência ligada por omissão.
        QCOMPARE(dlg.settings().transparent, true);

        // JPEG não tem alfa: o checkbox fica desabilitado e o settings
        // reflecte "sem transparência".
        QComboBox* format = nullptr;
        for (QComboBox* combo : dlg.findChildren<QComboBox*>())
        {
            if (combo->findData(QStringLiteral("png")) >= 0)
            {
                format = combo; // o combo de formato (o outro é a escala)
                break;
            }
        }
        QVERIFY(format != nullptr);
        QCheckBox* transparent = nullptr;
        for (QCheckBox* box : dlg.findChildren<QCheckBox*>())
            transparent = box;
        QVERIFY(transparent != nullptr);

        const int pngIndex = format->findData(QStringLiteral("png"));
        const int jpegIndex = format->findData(QStringLiteral("jpeg"));
        QVERIFY(pngIndex >= 0);
        QVERIFY(jpegIndex >= 0);

        format->setCurrentIndex(jpegIndex);
        QCOMPARE(transparent->isEnabled(), false);
        QCOMPARE(transparent->isChecked(), false);
        QCOMPARE(dlg.settings().transparent, false);

        // Voltar a PNG restaura a intenção do utilizador.
        format->setCurrentIndex(pngIndex);
        QCOMPARE(transparent->isEnabled(), true);
        QCOMPARE(dlg.settings().transparent, true);

        // Desligar a transparência é honrado pelos settings.
        transparent->setChecked(false);
        QCOMPARE(dlg.settings().transparent, false);

        // ...e sobrevive a um ida e volta pelo JPEG.
        format->setCurrentIndex(jpegIndex);
        QCOMPARE(dlg.settings().transparent, false);
        format->setCurrentIndex(pngIndex);
        QCOMPARE(dlg.settings().transparent, false);
    }
    void testVectorFormatsHaveInherentTransparencyAndScale()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        Document doc(640, 480, 96);
        auto layer = std::make_unique<ImageLayer>();
        const LayerId layerId = layer->id();
        doc.addLayer(std::move(layer));
        ExportDialog dlg(&doc, &i18n, layerId);

        QComboBox* format = nullptr;
        for (QComboBox* combo : dlg.findChildren<QComboBox*>())
            if (combo->findData(QStringLiteral("png")) >= 0) {
                format = combo;
                break;
            }
        QVERIFY(format != nullptr);
        QComboBox* scale = nullptr;
        for (QComboBox* combo : dlg.findChildren<QComboBox*>())
            if (combo != format && combo->findData(2.0) >= 0) {
                scale = combo;
                break;
            }
        QVERIFY(scale != nullptr);
        QCheckBox* transparent = nullptr;
        for (QCheckBox* box : dlg.findChildren<QCheckBox*>())
            transparent = box;
        QVERIFY(transparent != nullptr);

        scale->setCurrentIndex(scale->findData(2.0));
        for (const QString& fmt : {QStringLiteral("pdf"), QStringLiteral("svg")}) {
            const int index = format->findData(fmt);
            QVERIFY(index >= 0);
            format->setCurrentIndex(index);
            QCOMPARE(dlg.settings().scale, 2.0);
            // PDF/SVG preservam a transparência inerente; não é um toggle
            // destrutivo como em PNG/JPEG.
            QVERIFY(!transparent->isEnabled());
            QVERIFY(transparent->isChecked());
            QVERIFY(dlg.settings().transparent);
            // Exportação vetorial/híbrida é sempre do documento inteiro.
            const auto radios = dlg.findChildren<QRadioButton*>();
            for (QRadioButton* radio : radios)
                if (radio->text().contains(QLatin1String("layer"), Qt::CaseInsensitive))
                    QVERIFY(!radio->isEnabled());
        }
    }

    void outputSettingsCanBeRestoredWithoutReusingLayerScope()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();

        Document doc(1920, 1080, 96);
        auto layer = std::make_unique<ImageLayer>();
        const LayerId currentLayer = layer->id();
        doc.addLayer(std::move(layer));
        ExportDialog dlg(&doc, &i18n, currentLayer);

        ExportSettings requested;
        requested.format = QStringLiteral("webp");
        requested.quality = 67;
        requested.scale = 0.62;
        requested.transparent = false;
        requested.exportSelectedLayerOnly = true;
        requested.selectedLayerId = QUuid::createUuid(); // nunca restaurar
        dlg.setOutputSettings(requested);

        const ExportSettings actual = dlg.settings();
        QCOMPARE(actual.format, requested.format);
        QCOMPARE(actual.quality, requested.quality);
        QVERIFY(qAbs(actual.scale - requested.scale) < 0.0001);
        QCOMPARE(actual.transparent, requested.transparent);
        QVERIFY(!actual.exportSelectedLayerOnly);
        QCOMPARE(actual.selectedLayerId, currentLayer);
    }

    void reuseKeepsTransparencyChoiceAcrossForcedFormats()
    {
        QTemporaryDir tmpDir;
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        i18n.loadAvailableLanguages();
        Document doc(640, 480, 96);

        for (const bool wanted : {true, false}) {
            for (const QString& forcedFormat : {
                     QStringLiteral("jpeg"), QStringLiteral("pdf"), QStringLiteral("svg")}) {
                ExportDialog dialog(&doc, &i18n);
                ExportSettings requested;
                requested.format = QStringLiteral("png");
                requested.transparent = wanted;
                dialog.setOutputSettings(requested);
                QCOMPARE(dialog.settings().transparent, wanted);

                ExportSettings forced = dialog.settings();
                forced.format = forcedFormat;
                dialog.setOutputSettings(forced);
                QCOMPARE(dialog.settings().transparent,
                         forcedFormat != QStringLiteral("jpeg"));

                const ExportSettings remembered = dialog.outputSettingsForReuse();
                QCOMPARE(remembered.transparent, wanted);
                QVERIFY(!remembered.exportSelectedLayerOnly);
                QVERIFY(remembered.selectedLayerId.isNull());

                ExportSettings restoreAsPng = remembered;
                restoreAsPng.format = QStringLiteral("png");
                dialog.setOutputSettings(restoreAsPng);
                QCOMPARE(dialog.settings().transparent, wanted);
            }
        }
    }

    void outputFieldLabelsProvideAccessibleNames()
    {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        SettingsService settings(tmpDir.path() + "/settings.json");
        I18nService i18n(&settings, {":/locales"});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));

        Document doc(640, 480, 96);
        ExportDialog dlg(&doc, &i18n);

        QComboBox* format = nullptr;
        QComboBox* scale = nullptr;
        for (QComboBox* combo : dlg.findChildren<QComboBox*>()) {
            if (combo->findData(QStringLiteral("png")) >= 0)
                format = combo;
            if (combo->findData(2.0) >= 0)
                scale = combo;
        }
        QSpinBox* quality = dlg.findChild<QSpinBox*>();
        QVERIFY(format);
        QVERIFY(quality);
        QVERIFY(scale);

        const QList<QWidget*> fields = {format, quality, scale};
        const auto verify = [&dlg, &fields] {
            // As linhas usam QHBoxLayout, não QFormLayout::labelForField.
            for (QWidget* field : fields) {
                QLabel* label = nullptr;
                for (QLabel* candidate : dlg.findChildren<QLabel*>()) {
                    if (candidate->buddy() == field) {
                        label = candidate;
                        break;
                    }
                }
                QVERIFY(label);
                QVERIFY(!label->text().isEmpty());
                QCOMPARE(label->buddy(), field);
                QCOMPARE(field->accessibleName(), label->text());
            }
        };

        verify();
        QVERIFY(i18n.setLanguage(QStringLiteral("pt-BR")));
        verify();
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        verify();
    }
};

QTEST_MAIN(TestExportDialog)
#include "test_export_dialog.moc"
