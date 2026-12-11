#include "ImageImporter.h"

#include "PsdImporter.h"
#include "core/color/IccProfiles.h"

#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QImageReader>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace cc {
namespace {

bool startsWith(const QByteArray& bytes, const char* magic, int len)
{
    return bytes.left(len) == QByteArray(magic, len);
}

bool cssUrlsAreLocalFragments(const QString& value)
{
    static const QRegularExpression urlOpen(
        QStringLiteral(R"(url\s*\()"), QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatchIterator it = urlOpen.globalMatch(value);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        int pos = match.capturedEnd();
        while (pos < value.size() && value.at(pos).isSpace())
            ++pos;
        if (pos < value.size() && (value.at(pos) == QLatin1Char('\'')
                                   || value.at(pos) == QLatin1Char('"')))
            ++pos;
        while (pos < value.size() && value.at(pos).isSpace())
            ++pos;
        if (pos >= value.size() || value.at(pos) != QLatin1Char('#'))
            return false;
    }
    return true;
}

bool isSafeSvg(const QByteArray& bytes)
{
    const QString raw = QString::fromUtf8(bytes);
    const QString lowered = raw.toLower();
    if (lowered.contains(QStringLiteral("<!doctype"))
        || lowered.contains(QStringLiteral("<!entity"))
        || lowered.contains(QStringLiteral("<script"))
        || lowered.contains(QStringLiteral("<foreignobject"))
        || lowered.contains(QStringLiteral("@import"))
        || lowered.contains(QStringLiteral("javascript:"))
        || lowered.contains(QStringLiteral("file:"))
        || lowered.contains(QStringLiteral("data:")))
        return false;

    QXmlStreamReader xml(bytes);
    bool sawRoot = false;
    bool sawSvgRoot = false;
    bool inStyle = false;
    QString styleCss;
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (xml.hasError())
            return false;

        if (token == QXmlStreamReader::DTD
            || token == QXmlStreamReader::EntityReference
            || token == QXmlStreamReader::ProcessingInstruction)
            return false;

        if (token == QXmlStreamReader::StartElement) {
            const QString elementName = xml.name().toString().toLower();
            if (!sawRoot) {
                sawRoot = true;
                sawSvgRoot = elementName == QStringLiteral("svg");
                if (!sawSvgRoot)
                    return false;
            }
            if (elementName == QStringLiteral("script")
                || elementName == QStringLiteral("foreignobject")
                || elementName == QStringLiteral("iframe")
                || elementName == QStringLiteral("object")
                || elementName == QStringLiteral("embed")
                || elementName == QStringLiteral("audio")
                || elementName == QStringLiteral("video")
                || elementName == QStringLiteral("handler")
                || elementName == QStringLiteral("listener")
                || elementName == QStringLiteral("animate")
                || elementName == QStringLiteral("animatemotion")
                || elementName == QStringLiteral("animatetransform")
                || elementName == QStringLiteral("set")
                || elementName == QStringLiteral("discard"))
                return false;
            if (elementName == QStringLiteral("style")) {
                inStyle = true;
                styleCss.clear();
            }

            const QXmlStreamAttributes attributes = xml.attributes();
            for (const QXmlStreamAttribute& attribute : attributes) {
                const QString attributeName = attribute.name().toString().toLower();
                const QString qualifiedName = attribute.qualifiedName().toString().toLower();
                const QString value = attribute.value().toString();
                const QString trimmedValue = value.trimmed();
                if (attributeName.startsWith(QStringLiteral("on"))
                    || qualifiedName.startsWith(QStringLiteral("on"))
                    || qualifiedName.endsWith(QStringLiteral(":on")))
                    return false;
                if ((attributeName == QStringLiteral("href")
                     || attributeName == QStringLiteral("src")
                     || qualifiedName == QStringLiteral("xlink:href")
                     || qualifiedName.endsWith(QStringLiteral(":href"))
                     || qualifiedName.endsWith(QStringLiteral(":src")))
                    && !trimmedValue.isEmpty()
                    && !trimmedValue.startsWith(QLatin1Char('#')))
                    return false;
                if (!cssUrlsAreLocalFragments(value))
                    return false;
                if (value.toLower().contains(QStringLiteral("@import")))
                    return false;
                if (attributeName == QStringLiteral("style")
                    && value.contains(QLatin1Char('\\')))
                    return false;
            }
        } else if (token == QXmlStreamReader::Characters) {
            if (inStyle)
                styleCss += xml.text().toString();
        } else if (token == QXmlStreamReader::EndElement) {
            if (xml.name().toString().toLower() == QStringLiteral("style")) {
                const QString styleLowered = styleCss.toLower();
                if (styleLowered.contains(QStringLiteral("@import"))
                    || !cssUrlsAreLocalFragments(styleCss)
                    || styleCss.contains(QLatin1Char('\\')))
                    return false;
                inStyle = false;
                styleCss.clear();
            }
        }
    }
    return sawSvgRoot && !xml.hasError();
}

QString sniffFormat(const QByteArray& bytes)
{
    if (startsWith(bytes, "\x89PNG\r\n\x1a\n", 8))
        return QStringLiteral("png");
    if (startsWith(bytes, "\xFF\xD8\xFF", 3))
        return QStringLiteral("jpeg");
    if (bytes.size() > 12 && bytes.left(4) == QByteArray("RIFF")
        && bytes.mid(8, 4) == QByteArray("WEBP"))
        return QStringLiteral("webp");
    if (startsWith(bytes, "BM", 2))
        return QStringLiteral("bmp");
    if (startsWith(bytes, "8BPS", 4))
        return QStringLiteral("psd");
    // SVG só é aceite se o documento inteiro disponível for sanitizado.
    if (QString::fromUtf8(bytes).contains(QStringLiteral("<svg"), Qt::CaseInsensitive))
        return QStringLiteral("svg");
    return {};
}

} // namespace

ImportResult importImageFromFile(const QString& filePath,
                                 qint64 maxFileBytes, qint64 maxPixels)
{
    ImportResult result;

    QFile file(filePath);
    if (!file.exists()) {
        result.status = ImportStatus::FileNotFound;
        result.errorMessage = QStringLiteral("File does not exist: %1").arg(filePath);
        return result;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        result.status = ImportStatus::CannotRead;
        result.errorMessage =
            QStringLiteral("File cannot be opened for reading: %1").arg(filePath);
        return result;
    }
    if (file.size() > maxFileBytes) {
        result.status = ImportStatus::TooLarge;
        result.errorMessage =
            QStringLiteral("File exceeds the size limit (%1 bytes).").arg(file.size());
        return result;
    }

    result.encoded = file.readAll();
    file.close();

    result.format = sniffFormat(result.encoded);
    if (result.format.isEmpty()) {
        result.status = ImportStatus::UnsupportedFormat;
        result.errorMessage =
            QStringLiteral("Unrecognized image format (magic bytes).");
        return result;
    }

    if (result.format == QLatin1String("svg")) {
        if (!isSafeSvg(result.encoded)) {
            result.status = ImportStatus::UnsupportedFormat;
            result.errorMessage =
                QStringLiteral("Unsafe SVG rejected (scripts, DTD/entities, external/data references or invalid document).");
            return result;
        }
        if (!QImageReader::supportedImageFormats().contains(QByteArray("svg"))) {
            result.status = ImportStatus::UnsupportedFormat;
            result.errorMessage = QStringLiteral("SVG image plugin is not available in this Qt runtime.");
            return result;
        }

        QBuffer readerBuffer;
        readerBuffer.setData(result.encoded);
        if (!readerBuffer.open(QIODevice::ReadOnly)) {
            result.status = ImportStatus::CannotRead;
            result.errorMessage = QStringLiteral("Could not read SVG data.");
            return result;
        }
        QImageReader reader(&readerBuffer, QByteArray("svg"));
        reader.setAutoTransform(true);
        reader.setAllocationLimit(1100); // MB — cobre o cap de 256 MP
        QSize outputSize = reader.size();
        if (!outputSize.isValid() || outputSize.isEmpty())
            outputSize = QSize(1024, 1024);
        if (outputSize.width() < 1 || outputSize.height() < 1
            || qint64(outputSize.width()) * outputSize.height() > maxPixels) {
            result.status = ImportStatus::TooLarge;
            result.errorMessage = QStringLiteral("SVG output exceeds the pixel limit.");
            return result;
        }
        reader.setScaledSize(outputSize);
        result.image = reader.read();
        if (result.image.isNull()
            || qint64(result.image.width()) * result.image.height() > maxPixels) {
            result.status = result.image.isNull() ? ImportStatus::CorruptImage : ImportStatus::TooLarge;
            result.errorMessage = reader.errorString().isEmpty()
                ? QStringLiteral("SVG data is corrupted or cannot be rendered.")
                : reader.errorString();
            return result;
        }

        result.image = result.image.convertToFormat(QImage::Format_ARGB32);
        if (result.image.isNull()) {
            result.status = ImportStatus::CorruptImage;
            result.errorMessage = QStringLiteral("Could not convert rendered SVG to 8-bit pixels.");
            return result;
        }

        QByteArray png;
        QBuffer pngBuffer(&png);
        if (!pngBuffer.open(QIODevice::WriteOnly) || !result.image.save(&pngBuffer, "PNG")) {
            result.status = ImportStatus::CorruptImage;
            result.errorMessage = QStringLiteral("Could not re-encode safe SVG as PNG.");
            return result;
        }
        pngBuffer.close();
        result.encoded = std::move(png);
        result.format = QStringLiteral("png");   // never re-render untrusted SVG later
        result.status = ImportStatus::Ok;
        return result;
    }

    if (result.format == QLatin1String("psd")) {
        // PSD: decodifica só a imagem composta (flattened) e re-codifica como
        // PNG — o AssetStore guarda bytes decodificáveis por QImage.
        QString psdError;
        QImage composite;
        if (!decodePsdComposite(result.encoded, &composite, &psdError, maxPixels)) {
            result.status = ImportStatus::CorruptImage;
            result.errorMessage = psdError;
            return result;
        }
        QByteArray png;
        QBuffer buffer(&png);
        if (!buffer.open(QIODevice::WriteOnly) || !composite.save(&buffer, "PNG")) {
            result.status = ImportStatus::CorruptImage;
            result.errorMessage = QStringLiteral("Could not re-encode the PSD composite.");
            return result;
        }
        buffer.close();
        result.image = std::move(composite);
        result.encoded = std::move(png);
        result.format = QStringLiteral("png");
        result.status = ImportStatus::Ok;
        return result;
    }

    QBuffer readerBuffer;
    readerBuffer.setData(result.encoded);
    readerBuffer.open(QIODevice::ReadOnly);
    QImageReader reader(&readerBuffer, result.format.toLatin1());
    reader.setAutoTransform(true);
    // Permitir até ao cap do projeto (256 MP ≈ 977 MB ARGB32); o check de
    // píxeis abaixo rejeita o que passar disso. Sem isto, o limite default do
    // Qt (256 MB) bloqueava imagens válidas entre 64–256 MP.
    reader.setAllocationLimit(1100); // MB

    const QSize headerSize = reader.size();
    if (headerSize.isValid()) {
        const qint64 headerPixels = qint64(headerSize.width()) * headerSize.height();
        if (headerPixels > maxPixels) {
            result.status = ImportStatus::TooLarge;
            result.errorMessage =
                QStringLiteral("Image exceeds the pixel limit (%1 MP).")
                    .arg(headerPixels / (1000.0 * 1000.0), 0, 'f', 1);
            return result;
        }
    }

    result.image = reader.read();
    if (result.image.isNull()) {
        result.status = ImportStatus::CorruptImage;
        result.errorMessage =
            QStringLiteral("Image data is corrupted or truncated.");
        return result;
    }

    const qint64 pixels = qint64(result.image.width()) * result.image.height();
    if (pixels > maxPixels) {
        result.status = ImportStatus::TooLarge;
        result.errorMessage =
            QStringLiteral("Image exceeds the pixel limit (%1 MP).")
                .arg(pixels / (1000.0 * 1000.0), 0, 'f', 1);
        return result;
    }

    // Preserve the source profile verbatim. Recognition only chooses the
    // initial working space; an unknown custom profile still round-trips.
    if (result.format == QLatin1String("png"))
        result.iccProfile = extractIccProfileFromPng(result.encoded);
    else if (result.format == QLatin1String("jpeg"))
        result.iccProfile = extractIccProfileFromJpeg(result.encoded);
    else if (result.format == QLatin1String("webp"))
        result.iccProfile = extractIccProfileFromWebp(result.encoded);
    result.colorSpace = colorSpaceForProfile(result.iccProfile);

    result.status = ImportStatus::Ok;
    return result;
}

bool convertImportToColorSpace(ImportResult& result, const QByteArray& targetProfile)
{
    if (result.status != ImportStatus::Ok || result.image.isNull() || targetProfile.isEmpty())
        return false;
    if (result.iccProfile == targetProfile)
        return true;

    QColorSpace source = QColorSpace::fromIccProfile(result.iccProfile);
    if (!source.isValid())
        source = result.image.colorSpace();
    const QColorSpace target = QColorSpace::fromIccProfile(targetProfile);
    if (!source.isValid() || !target.isValid())
        return false;
    if (source == target)
        return true;

    QImage converted = result.image;
    converted.setColorSpace(source);
    converted = converted.convertedToColorSpace(target);
    if (converted.isNull())
        return false;

    // The AssetStore keeps encoded bytes, not result.image. Re-encode the
    // converted pixels losslessly and tag them with the target profile.
    QByteArray encoded;
    QBuffer buffer(&encoded);
    if (!buffer.open(QIODevice::WriteOnly) || !converted.save(&buffer, "PNG"))
        return false;
    buffer.close();
    if (!embedIccProfileInPng(encoded, targetProfile))
        return false;

    result.image = std::move(converted);
    result.encoded = std::move(encoded);
    result.format = QStringLiteral("png");
    result.iccProfile = targetProfile;
    result.colorSpace = colorSpaceForProfile(targetProfile);
    return true;
}

} // namespace cc
