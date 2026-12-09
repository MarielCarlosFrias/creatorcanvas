#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/batchdialog.h"

using namespace cc;

class TestBatchDialog final : public QObject
{
    Q_OBJECT

private slots:
    void manualDirectoryAndUnicodeDimensionsAreAccepted()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        BatchDialog dialog(&i18n);
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.png"))});
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.png"))});
        QCOMPARE(dialog.inputFiles().size(), 1);

        auto* output = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchOutputDirectoryEdit"));
        auto* resizeCheck = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchResizeCheck"));
        auto* resizeEdit = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchResizeEdit"));
        auto* aspect = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchKeepAspectRatio"));
        auto* start = dialog.findChild<QPushButton*>(
            QStringLiteral("BatchStartButton"));
        QVERIFY(output && resizeCheck && resizeEdit && aspect && start);
        QVERIFY(aspect->isChecked());
        QVERIFY(!aspect->isEnabled());
        output->setText(QStringLiteral("  %1  ").arg(dir.path()));
        resizeCheck->setChecked(true);
        QVERIFY(aspect->isEnabled());
        aspect->setChecked(false);
        resizeEdit->setText(QStringLiteral("640×360"));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QTest::mouseClick(start, Qt::LeftButton);

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(dialog.outputDirectory(), dir.path());
        QCOMPARE(dialog.resizeSize(), QSize(640, 360));
        QVERIFY(!dialog.keepAspectRatio());
        QVERIFY(dialog.operations().contains(QStringLiteral("resize")));
        QVERIFY(dialog.outputFormat().isEmpty());
    }

    void invalidDirectoryShowsWarning()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        BatchDialog dialog(&i18n);
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.png"))});
        auto* output = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchOutputDirectoryEdit"));
        auto* format = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchFormatCheck"));
        auto* start = dialog.findChild<QPushButton*>(
            QStringLiteral("BatchStartButton"));
        QVERIFY(output && format && start);
        output->setText(dir.filePath(QStringLiteral("missing")));
        format->setChecked(true);
        dialog.show();

        QString warning;
        QTimer::singleShot(0, [&warning] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box);
            warning = box->text();
            box->accept();
        });
        QTest::mouseClick(start, Qt::LeftButton);
        QVERIFY(warning.contains(QStringLiteral("does not exist"), Qt::CaseInsensitive));
        QVERIFY(dialog.result() != static_cast<int>(QDialog::Accepted));
    }

    void missingOperationShowsWarning()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        BatchDialog dialog(&i18n);
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.png"))});
        auto* output = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchOutputDirectoryEdit"));
        auto* start = dialog.findChild<QPushButton*>(
            QStringLiteral("BatchStartButton"));
        QVERIFY(output && start);
        output->setText(dir.path());
        dialog.show();

        QString warning;
        QTimer::singleShot(0, [&warning] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box);
            warning = box->text();
            box->accept();
        });
        QTest::mouseClick(start, Qt::LeftButton);
        QVERIFY(warning.contains(QStringLiteral("at least one operation"), Qt::CaseInsensitive));
        QVERIFY(dialog.result() != static_cast<int>(QDialog::Accepted));
    }

    void rotationAndFlipAreAcceptedAsOperations()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        BatchDialog dialog(&i18n);
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.png"))});
        auto* output = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchOutputDirectoryEdit"));
        auto* rotate = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchRotateCheck"));
        auto* rotation = dialog.findChild<QComboBox*>(
            QStringLiteral("BatchRotateCombo"));
        auto* horizontal = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchFlipHorizontal"));
        auto* vertical = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchFlipVertical"));
        auto* start = dialog.findChild<QPushButton*>(
            QStringLiteral("BatchStartButton"));
        QVERIFY(output && rotate && rotation && horizontal && vertical && start);
        QVERIFY(!rotation->isEnabled());
        output->setText(dir.path());
        rotate->setChecked(true);
        QVERIFY(rotation->isEnabled());
        rotation->setCurrentIndex(rotation->findData(QStringLiteral("rotate270")));
        horizontal->setChecked(true);
        vertical->setChecked(true);
        dialog.show();
        QTest::mouseClick(start, Qt::LeftButton);

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(dialog.operations().contains(QStringLiteral("rotate270")));
        QVERIFY(dialog.operations().contains(QStringLiteral("flip-horizontal")));
        QVERIFY(dialog.operations().contains(QStringLiteral("flip-vertical")));
        QVERIFY(dialog.outputFormat().isEmpty());
    }

    void qualityRequiresJpegOrWebpConversion()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsService settings(dir.filePath(QStringLiteral("settings.ini")));
        I18nService i18n(&settings, {QStringLiteral(":/locales")});
        QVERIFY(i18n.loadAvailableLanguages());
        QVERIFY(i18n.setLanguage(QStringLiteral("en")));
        BatchDialog dialog(&i18n);
        dialog.addInputFiles({dir.filePath(QStringLiteral("input.jpg"))});
        auto* output = dialog.findChild<QLineEdit*>(
            QStringLiteral("BatchOutputDirectoryEdit"));
        auto* quality = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchQualityCheck"));
        auto* format = dialog.findChild<QCheckBox*>(
            QStringLiteral("BatchFormatCheck"));
        auto* combo = dialog.findChild<QComboBox*>(
            QStringLiteral("BatchFormatCombo"));
        auto* start = dialog.findChild<QPushButton*>(
            QStringLiteral("BatchStartButton"));
        QVERIFY(output && quality && format && combo && start);
        output->setText(dir.path());
        quality->setChecked(true);
        dialog.show();

        const auto expectFormatWarning = [&] {
            QString warning;
            QTimer::singleShot(0, [&warning] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(box);
                warning = box->text();
                box->accept();
            });
            QTest::mouseClick(start, Qt::LeftButton);
            QVERIFY(warning.contains(QStringLiteral("Convert Format"), Qt::CaseInsensitive));
            QVERIFY(warning.contains(QStringLiteral("JPEG or WebP"), Qt::CaseInsensitive));
            QVERIFY(dialog.result() != static_cast<int>(QDialog::Accepted));
        };

        // Quality sozinha não pode converter a entrada implicitamente para PNG.
        expectFormatWarning();
        // Converter para PNG/PDF/SVG também não torna a qualidade uma ação útil.
        format->setChecked(true);
        expectFormatWarning();

        combo->setCurrentText(QStringLiteral("JPEG"));
        QTest::mouseClick(start, Qt::LeftButton);
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(dialog.outputFormat(), QByteArray("jpg"));
        QVERIFY(dialog.operations().contains(QStringLiteral("convert")));
        QVERIFY(dialog.operations().contains(QStringLiteral("quality")));
    }
};

QTEST_MAIN(TestBatchDialog)
#include "test_batch_dialog.moc"
