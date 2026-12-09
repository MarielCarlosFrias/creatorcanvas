#include "services/AIEnhance.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace cc;

class TestAIEnhance final : public QObject {
    Q_OBJECT

private slots:
    void rejectsInvalidInput()
    {
        const AIEnhanceResult result = AIEnhance::enhance(QImage());
        QCOMPARE(static_cast<int>(result.status), static_cast<int>(AIEnhanceStatus::Failed));
    }

    void reportsUnavailableWithoutBackend()
    {
        const QByteArray old = qgetenv("CC_AI_ENHANCE_COMMAND");
        qunsetenv("CC_AI_ENHANCE_COMMAND");
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::red);
        const AIEnhanceResult result = AIEnhance::enhance(image);
        if (!old.isEmpty()) qputenv("CC_AI_ENHANCE_COMMAND", old);
        QCOMPARE(static_cast<int>(result.status), static_cast<int>(AIEnhanceStatus::Unavailable));
    }

#ifdef Q_OS_UNIX
    void externalBackendReceivesInputAndReturnsValidatedImage()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const QString executable = tools.filePath(QStringLiteral("enhance"));
        QFile script(executable);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray source = QByteArrayLiteral("#!/bin/sh\ncp \"$1\" \"$2\"\n");
        QCOMPARE(script.write(source), source.size());
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));

        const QByteArray old = qgetenv("CC_AI_ENHANCE_COMMAND");
        qputenv("CC_AI_ENHANCE_COMMAND", executable.toUtf8());
        QImage image(16, 12, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        const AIEnhanceResult result = AIEnhance::enhance(image, 10000);
        if (old.isEmpty()) qunsetenv("CC_AI_ENHANCE_COMMAND");
        else qputenv("CC_AI_ENHANCE_COMMAND", old);

        QCOMPARE(static_cast<int>(result.status), static_cast<int>(AIEnhanceStatus::Ok));
        QCOMPARE(result.image.size(), image.size());
    }

    void rejectsMissingOrInvalidOutput()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const QString executable = tools.filePath(QStringLiteral("enhance"));
        QFile script(executable);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray source = QByteArrayLiteral("#!/bin/sh\nprintf junk > \"$2\"\n");
        QCOMPARE(script.write(source), source.size());
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));
        const QByteArray old = qgetenv("CC_AI_ENHANCE_COMMAND");
        qputenv("CC_AI_ENHANCE_COMMAND", executable.toUtf8());
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::white);
        const AIEnhanceResult result = AIEnhance::enhance(image, 10000);
        if (old.isEmpty()) qunsetenv("CC_AI_ENHANCE_COMMAND");
        else qputenv("CC_AI_ENHANCE_COMMAND", old);
        QCOMPARE(static_cast<int>(result.status), static_cast<int>(AIEnhanceStatus::Failed));
    }
#endif
};

QTEST_GUILESS_MAIN(TestAIEnhance)
#include "test_ai_enhance.moc"
