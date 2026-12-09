#include "services/OCR.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

using namespace cc;

class TestOCR final : public QObject {
    Q_OBJECT

private slots:
    void validatesInputAndLanguage()
    {
        QCOMPARE(static_cast<int>(OCR::recognizeText(QImage()).status),
                 static_cast<int>(OCRStatus::Failed));
        QVERIFY(OCR::validLanguage(QStringLiteral("eng")));
        QVERIFY(OCR::validLanguage(QStringLiteral("por+eng")));
        QVERIFY(OCR::validLanguage(QStringLiteral("swe")));
        QVERIFY(!OCR::validLanguage(QString()));
        QVERIFY(!OCR::validLanguage(QStringLiteral("eng;id")));
        QVERIFY(!OCR::validLanguage(QStringLiteral("../eng")));
        QVERIFY(!OCR::validLanguage(QStringLiteral("eng -l")));

        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::black);
        const OCRResult invalidLanguage = OCR::recognizeText(image, QStringLiteral("eng;id"));
        QCOMPARE(static_cast<int>(invalidLanguage.status), static_cast<int>(OCRStatus::Failed));
    }

    void reportsUnavailableWhenNoBackendExists()
    {
        if (OCR::isAvailable())
            QSKIP("Tesseract is installed in this environment.");
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::white);
        const OCRResult result = OCR::recognizeText(image);
        QCOMPARE(static_cast<int>(result.status), static_cast<int>(OCRStatus::Unavailable));
    }

#ifdef Q_OS_UNIX
    void usesArgumentVectorAndReadsOutputBaseText()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const QString executable = tools.filePath(QStringLiteral("tesseract"));
        QFile script(executable);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray source =
            QByteArrayLiteral("#!/bin/sh\nprintf 'hello OCR\\n' > \"$2.txt\"\n");
        QCOMPARE(script.write(source), source.size());
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", tools.path().toUtf8() + QByteArrayLiteral(":") + oldPath);
        QImage image(8, 8, QImage::Format_ARGB32);
        image.fill(Qt::black);
        const OCRResult result = OCR::recognizeText(image, QStringLiteral("eng+por"), 10000);
        qputenv("PATH", oldPath);

        QCOMPARE(static_cast<int>(result.status), static_cast<int>(OCRStatus::Ok));
        QVERIFY(result.error.isEmpty());
        QCOMPARE(result.text, QStringLiteral("hello OCR\n"));
    }

    void propagatesBackendFailure()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const QString executable = tools.filePath(QStringLiteral("tesseract"));
        QFile script(executable);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray source = QByteArrayLiteral("#!/bin/sh\necho failed >&2\nexit 2\n");
        QCOMPARE(script.write(source), source.size());
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", tools.path().toUtf8() + QByteArrayLiteral(":") + oldPath);
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::white);
        const OCRResult result = OCR::recognizeText(image);
        qputenv("PATH", oldPath);
        QCOMPARE(static_cast<int>(result.status), static_cast<int>(OCRStatus::Failed));
        QVERIFY(result.error.contains(QStringLiteral("failed")));
    }
#endif
};

QTEST_GUILESS_MAIN(TestOCR)
#include "test_ocr.moc"
