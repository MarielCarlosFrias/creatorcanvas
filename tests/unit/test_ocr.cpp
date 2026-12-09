#include "services/OCR.h"

#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

using namespace cc;

class TestOCR final : public QObject {
    Q_OBJECT

private slots:
    void recognizesCleanIntegerCellMonospaceLine()
    {
        const QString text = QStringLiteral("HELLO WORLD 123 AbC");
        QFont font(QStringLiteral("Monospace"));
        font.setStyleHint(QFont::Monospace);
        font.setPixelSize(24);
        font.setKerning(false);
        font.setStyleStrategy(QFont::NoAntialias);
        QFontMetrics metrics(font);
        int cellWidth = metrics.horizontalAdvance(QLatin1Char('M'));
        if (cellWidth < 1)
            cellWidth = metrics.maxWidth();
        QImage image(QSize(cellWidth * text.size(), metrics.height()), QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setRenderHint(QPainter::TextAntialiasing, false);
        painter.setFont(font);
        painter.setPen(Qt::black);
        for (int i = 0; i < text.size(); ++i)
            painter.drawText(i * cellWidth, metrics.ascent(), QString(text.at(i)));
        painter.end();

        const OCRResult result = OCR::recognizeSimpleText(image);
        QVERIFY2(result.status == OCRStatus::Ok, qPrintable(result.error));
        QCOMPARE(result.text, text);
    }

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

QTEST_MAIN(TestOCR)
#include "test_ocr.moc"
