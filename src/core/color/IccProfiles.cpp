#include "IccProfiles.h"

#include <QFile>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace cc {

namespace {

// ---------------------------------------------------------------- PNG bits --
// PNG chunk: [length:4 BE][type:4][data:length][crc:4]. The signature is the
// 8-byte document header; IEND is always the last chunk.
constexpr std::array<std::uint8_t, 8> kPngSignature{
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};

std::uint32_t readBE32(const std::uint8_t* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

void appendBE32(QByteArray& out, std::uint32_t value)
{
    out.append(static_cast<char>((value >> 24) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

const std::array<std::uint32_t, 256>& crcTable()
{
    // Inicialização estática local é thread-safe desde C++11. A versão
    // anterior (static bool built) tinha uma data race quando uma exportação
    // em worker e uma fatia Web na GUI incorporavam ICC em simultâneo.
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> values{};
        for (std::uint32_t n = 0; n < 256; ++n)
        {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k)
                c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
            values[n] = c;
        }
        return values;
    }();
    return table;
}

std::uint32_t crc32Update(std::uint32_t crc, const std::uint8_t* data,
                          std::size_t length)
{
    const auto& table = crcTable();
    crc ^= 0xFFFFFFFFU;
    for (std::size_t i = 0; i < length; ++i)
        crc = table[(crc ^ data[i]) & 0xFFU] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFU;
}

QByteArray pngChunk(const char type[4], const QByteArray& data)
{
    QByteArray chunk;
    appendBE32(chunk, static_cast<std::uint32_t>(data.size()));
    chunk.append(type, 4);
    chunk.append(data);
    appendBE32(chunk, crc32Update(0,
                                  reinterpret_cast<const std::uint8_t*>(chunk.constData() + 4),
                                  static_cast<std::size_t>(chunk.size() - 4)));
    return chunk;
}

bool looksLikePng(const QByteArray& bytes)
{
    return bytes.size() > static_cast<int>(sizeof(kPngSignature)) &&
           std::equal(kPngSignature.begin(), kPngSignature.end(),
                      reinterpret_cast<const std::uint8_t*>(bytes.constData()));
}

bool looksLikeJpeg(const QByteArray& bytes)
{
    return bytes.size() > 4 &&
           static_cast<std::uint8_t>(bytes[0]) == 0xFF &&
           static_cast<std::uint8_t>(bytes[1]) == 0xD8;
}

bool looksLikeWebp(const QByteArray& bytes)
{
    return bytes.size() >= 12 && bytes.left(4) == QByteArray("RIFF") &&
           bytes.mid(8, 4) == QByteArray("WEBP");
}

std::uint32_t readLE32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint32_t readLE16(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8);
}

std::uint32_t readLE24(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16);
}

void appendLE24(QByteArray& out, std::uint32_t value)
{
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
}

void appendLE32(QByteArray& out, std::uint32_t value)
{
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 24) & 0xFF));
}

QByteArray webpChunk(const char type[4], const QByteArray& data)
{
    QByteArray chunk(type, 4);
    appendLE32(chunk, static_cast<std::uint32_t>(data.size()));
    chunk.append(data);
    if ((data.size() & 1) != 0)
        chunk.append('\0'); // RIFF chunks are padded to an even byte count
    return chunk;
}

bool looksLikeIccProfile(const QByteArray& profile)
{
    if (profile.size() < 128)
        return false;
    const auto* raw = reinterpret_cast<const std::uint8_t*>(profile.constData());
    if (readBE32(raw) != static_cast<std::uint32_t>(profile.size()))
        return false; // the header size field must match the payload
    return raw[36] == 'a' && raw[37] == 'c' && raw[38] == 's' && raw[39] == 'p';
}

// ----------------------------------------------------------- profile lookup --
struct Candidate
{
    ColorSpace space;
    QLatin1StringView fileName;
};

const std::array<Candidate, 22>& profileCandidates()
{
    static const std::array<Candidate, 22> candidates{{
        {ColorSpace::sRGB, QLatin1StringView("srgb.icc")},
        {ColorSpace::sRGB, QLatin1StringView("sRGB.icc")},
        {ColorSpace::sRGB, QLatin1StringView("esrgb.icc")},
        {ColorSpace::sRGB, QLatin1StringView("sRGB Color Space Profile.icm")},
        {ColorSpace::sRGB, QLatin1StringView("sRGB IEC61966-2.1.icm")},
        {ColorSpace::AdobeRGB, QLatin1StringView("a98.icc")},
        {ColorSpace::AdobeRGB, QLatin1StringView("AdobeRGB1998.icc")},
        {ColorSpace::AdobeRGB, QLatin1StringView("compatibleWithAdobeRGB1998.icc")},
        {ColorSpace::AdobeRGB, QLatin1StringView("compat-a98.icc")},
        {ColorSpace::AdobeRGB, QLatin1StringView("AdobeRGB1998.icm")},
        {ColorSpace::DisplayP3, QLatin1StringView("P3.icc")},
        {ColorSpace::DisplayP3, QLatin1StringView("displayp3.icc")},
        {ColorSpace::DisplayP3, QLatin1StringView("DisplayP3.icc")},
        {ColorSpace::DisplayP3, QLatin1StringView("Display P3.icm")},
        {ColorSpace::CMYK, QLatin1StringView("default_cmyk.icc")},
        {ColorSpace::CMYK, QLatin1StringView("USWebCoatedSWOP.icc")},
        {ColorSpace::CMYK, QLatin1StringView("USWebCoatedSWOP.icm")},
        {ColorSpace::Grayscale, QLatin1StringView("default_gray.icc")},
        {ColorSpace::Grayscale, QLatin1StringView("ps_gray.icc")},
        {ColorSpace::Grayscale, QLatin1StringView("Gray.icm")},
        {ColorSpace::Lab, QLatin1StringView("lab.icc")},
        {ColorSpace::Lab, QLatin1StringView("Lab.icm")},
    }};
    return candidates;
}

QStringList profileDirectories()
{
    QStringList dirs;
    const QString overrideDir = QProcessEnvironment::systemEnvironment().value(QStringLiteral("CC_ICC_DIR"));
    if (!overrideDir.isEmpty())
        dirs << overrideDir;

    dirs << QStringLiteral("/usr/share/color/icc")
         << QStringLiteral("/usr/local/share/color/icc")
         << QStringLiteral("/usr/share/color/icc/colord")
         << QStringLiteral("/usr/share/color/icc/ghostscript")
#if defined(Q_OS_MACOS)
         << QStringLiteral("/Library/ColorSync/Profiles")
         << QStringLiteral("/System/Library/ColorSync/Profiles")
#elif defined(Q_OS_WIN)
         << QStringLiteral("C:/Windows/System32/spool/drivers/color")
#endif
        ;
    for (const QString& searchPath : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        dirs << searchPath + QStringLiteral("/color/icc");
    return dirs;
}

struct ResolvedProfile
{
    QByteArray bytes;
    QString path;
};

ResolvedProfile resolveProfile(ColorSpace space)
{
    for (const QString& dir : profileDirectories())
    {
        for (const Candidate& candidate : profileCandidates())
        {
            if (candidate.space != space)
                continue;
            const QString path = dir + QStringLiteral("/") + candidate.fileName;
            if (!QFile::exists(path))
                continue;
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray bytes = file.readAll();
            if (looksLikeIccProfile(bytes))
                return {bytes, path};
        }
    }
    return {};
}

} // namespace

QByteArray iccProfileFor(ColorSpace space)
{
    return resolveProfile(space).bytes;
}

QString iccProfilePathFor(ColorSpace space)
{
    return resolveProfile(space).path;
}

std::optional<ColorSpace> colorSpaceForProfile(const QByteArray& profile)
{
    if (profile.isEmpty())
        return std::nullopt;
    constexpr ColorSpace spaces[] = {
        ColorSpace::sRGB, ColorSpace::AdobeRGB, ColorSpace::DisplayP3,
        ColorSpace::CMYK, ColorSpace::Grayscale, ColorSpace::Lab};
    for (const ColorSpace space : spaces) {
        if (iccProfileFor(space) == profile)
            return space;
    }
    return std::nullopt;
}

QByteArray extractIccProfileFromPng(const QByteArray& png)
{
    if (!looksLikePng(png))
        return {};

    const auto* raw = reinterpret_cast<const std::uint8_t*>(png.constData());
    std::size_t offset = sizeof(kPngSignature);
    while (offset + 8 <= static_cast<std::size_t>(png.size()))
    {
        const std::uint32_t length = readBE32(raw + offset);
        const char* type = png.constData() + offset + 4;
        const std::size_t dataStart = offset + 8;
        if (dataStart + static_cast<std::size_t>(length) + 4 >
            static_cast<std::size_t>(png.size()))
            return {}; // truncated

        if (std::strncmp(type, "iCCP", 4) == 0)
        {
            const char* data = png.constData() + dataStart;
            // keyword (NUL-terminated), compression method, zlib stream.
            const auto keywordEnd = static_cast<std::size_t>(
                std::find(data, data + length, '\0') - data);
            if (keywordEnd + 2 > static_cast<std::size_t>(length))
                return {};
            const QByteArray compressed(data + keywordEnd + 2,
                                        static_cast<int>(length - keywordEnd - 2));
            // qUncompress expects the 4-byte uncompressed-size header that
            // qCompress writes; iCCP carries only the raw zlib stream, so a
            // placeholder header is prepended (Qt grows past the hint).
            QByteArray withHeader;
            withHeader.resize(4);
            withHeader.append(compressed);
            return qUncompress(withHeader);
        }
        offset = dataStart + length + 4;
    }
    return {};
}

bool embedIccProfileInPng(QByteArray& png, const QByteArray& profile)
{
    if (!looksLikePng(png) || !looksLikeIccProfile(profile))
        return false;

    // Drop any existing iCCP first, so the payload stays canonical.
    {
        QByteArray rebuilt;
        rebuilt.reserve(png.size());
        const auto* raw = reinterpret_cast<const std::uint8_t*>(png.constData());
        rebuilt.append(png.constData(), static_cast<int>(sizeof(kPngSignature)));
        std::size_t offset = sizeof(kPngSignature);
        bool inserted = false;
        while (offset + 8 <= static_cast<std::size_t>(png.size()))
        {
            const std::uint32_t length = readBE32(raw + offset);
            const std::size_t dataStart = offset + 8;
            if (dataStart + static_cast<std::size_t>(length) + 4 >
                static_cast<std::size_t>(png.size()))
                return false; // truncated
            const char* type = png.constData() + offset + 4;
            const bool isIcc = std::strncmp(type, "iCCP", 4) == 0;
            const bool insertBefore = std::strncmp(type, "IDAT", 4) == 0 ||
                                      std::strncmp(type, "IEND", 4) == 0;
            if (!isIcc && !inserted && insertBefore)
            {
                // iCCP must precede IDAT: many readers stop inspecting
                // ancillary chunks once image data starts. IEND is only a
                // fallback for degenerate payloads.
                QByteArray payload;
                payload.append("ICC Profile");
                payload.append('\0');
                payload.append('\0'); // zlib compression method
                payload.append(qCompress(profile).mid(4)); // strip zlib size header
                rebuilt.append(pngChunk("iCCP", payload));
                inserted = true;
            }
            if (!isIcc)
                rebuilt.append(png.constData() + offset,
                               static_cast<int>(dataStart + length + 4 - offset));
            offset = dataStart + length + 4;
        }
        if (!inserted)
            return false;
        png = rebuilt;
    }
    return true;
}

QByteArray extractIccProfileFromJpeg(const QByteArray& jpeg)
{
    if (!looksLikeJpeg(jpeg))
        return {};

    QByteArray profile;
    const auto* raw = reinterpret_cast<const std::uint8_t*>(jpeg.constData());
    std::size_t offset = 2; // after SOI
    int expected = -1;
    int seen = 0;
    while (offset + 4 <= static_cast<std::size_t>(jpeg.size()))
    {
        if (raw[offset] != 0xFF)
            return {};
        const std::uint8_t marker = raw[offset + 1];
        if (marker == 0xD9) // EOI
            break;
        if (marker == 0xDA) // SOS: image data starts, headers are over
            break;
        const std::uint32_t length = (static_cast<std::uint32_t>(raw[offset + 2]) << 8) |
                                     static_cast<std::uint32_t>(raw[offset + 3]);
        const std::size_t dataStart = offset + 4;
        if (length < 2 || dataStart + length - 2 > static_cast<std::size_t>(jpeg.size()))
            return {};
        const char* data = jpeg.constData() + dataStart;
        const std::size_t dataLength = length - 2;
        if (marker == 0xE2 && dataLength > 14 &&
            std::strncmp(data, "ICC_PROFILE\0", 12) == 0)
        {
            const auto total = static_cast<int>(static_cast<std::uint8_t>(data[13]));
            if (seen == 0)
            {
                expected = total;
                profile.reserve(static_cast<int>(static_cast<std::size_t>(total) * dataLength));
            }
            profile.append(data + 14, static_cast<int>(dataLength - 14));
            ++seen;
            if (expected > 0 && seen >= expected)
                break;
        }
        offset = dataStart + dataLength;
    }
    return (expected > 0 && seen == expected) ? profile : QByteArray();
}

bool embedIccProfileInJpeg(QByteArray& jpeg, const QByteArray& profile)
{
    if (!looksLikeJpeg(jpeg) || !looksLikeIccProfile(profile))
        return false;

    // Drop existing ICC APP2 markers; insert ours right after SOI (readers
    // skip unknown APPn markers and the ICC profile is order-independent
    // among them). Everything else is copied verbatim.
    QByteArray markers;
    // A JPEG marker's length field is 16 bits and includes the field itself:
    // the payload per APP2 marker may not exceed 65535 - 2 (length) - 14
    // ("ICC_PROFILE\0" + sequence + total) = 65519, or the field wraps and
    // corrupts the file.
    constexpr int chunkMax = 65535 - 2 - 14;
    const int parts = (static_cast<int>(profile.size()) + chunkMax - 1) / chunkMax;
    for (int part = 0; part < parts; ++part)
    {
        const int chunkOffset = part * chunkMax;
        const int chunkSize = std::min<int>(chunkMax, static_cast<int>(profile.size()) - chunkOffset);
        const int length = 2 + 12 + 2 + chunkSize;
        QByteArray segment;
        segment.append('\xFF').append('\xE2'); // APP2
        segment.append(static_cast<char>((length >> 8) & 0xFF));
        segment.append(static_cast<char>(length & 0xFF));
        segment.append("ICC_PROFILE");
        segment.append('\0');
        segment.append(static_cast<char>(part + 1));
        segment.append(static_cast<char>(parts));
        segment.append(profile.constData() + chunkOffset, chunkSize);
        markers.append(segment);
    }

    QByteArray body;
    body.append(jpeg.constData(), 2); // SOI
    body.append(markers);

    const auto* raw = reinterpret_cast<const std::uint8_t*>(jpeg.constData());
    std::size_t offset = 2;
    bool sawImageData = false;
    while (offset + 4 <= static_cast<std::size_t>(jpeg.size()))
    {
        if (raw[offset] != 0xFF)
            return false;
        const std::uint8_t marker = raw[offset + 1];
        if (marker == 0xDA || marker == 0xD9) {
            sawImageData = true;
            break;
        }
        const std::uint32_t length = (static_cast<std::uint32_t>(raw[offset + 2]) << 8) |
                                     static_cast<std::uint32_t>(raw[offset + 3]);
        const std::size_t segmentEnd = offset + 2 + length;
        if (length < 2 || segmentEnd > static_cast<std::size_t>(jpeg.size()))
            return false;
        const char* data = jpeg.constData() + offset + 4;
        const bool isIcc = marker == 0xE2 && length >= 16 &&
                           std::strncmp(data, "ICC_PROFILE", 12) == 0;
        if (!isIcc)
            body.append(jpeg.constData() + offset, static_cast<int>(segmentEnd - offset));
        offset = segmentEnd;
    }
    if (!sawImageData)
        return false;
    body.append(jpeg.constData() + offset, static_cast<int>(jpeg.size() - offset));

    jpeg = body;
    return true;
}

QByteArray extractIccProfileFromWebp(const QByteArray& webp)
{
    if (!looksLikeWebp(webp))
        return {};
    const auto* raw = reinterpret_cast<const std::uint8_t*>(webp.constData());
    std::size_t offset = 12;
    while (offset + 8 <= static_cast<std::size_t>(webp.size()))
    {
        const char* type = webp.constData() + offset;
        const std::uint32_t length = readLE32(raw + offset + 4);
        const std::size_t dataStart = offset + 8;
        if (dataStart + length > static_cast<std::size_t>(webp.size()))
            return {};
        if (std::strncmp(type, "ICCP", 4) == 0)
            return webp.mid(static_cast<int>(dataStart), static_cast<int>(length));
        offset = dataStart + length + (length & 1U);
    }
    return {};
}

bool embedIccProfileInWebp(QByteArray& webp, const QByteArray& profile)
{
    if (!looksLikeWebp(webp) || !looksLikeIccProfile(profile))
        return false;

    const auto* raw = reinterpret_cast<const std::uint8_t*>(webp.constData());
    if (readLE32(raw + 4) + 8 != static_cast<std::uint32_t>(webp.size()))
        return false; // truncated or inconsistent RIFF payload

    // First pass: find the canvas size. VP8X carries it directly; otherwise it
    // is derived from the VP8 (lossy) or VP8L (lossless) image chunk.
    bool hasVp8x = false;
    std::uint32_t canvasW = 0;
    std::uint32_t canvasH = 0;
    {
        std::size_t scan = 12;
        while (scan + 8 <= static_cast<std::size_t>(webp.size()))
        {
            const char* type = webp.constData() + scan;
            const std::uint32_t length = readLE32(raw + scan + 4);
            const std::size_t dataStart = scan + 8;
            if (dataStart + length > static_cast<std::size_t>(webp.size()))
                return false;
            const std::uint8_t* data = raw + dataStart;
            if (std::strncmp(type, "VP8X", 4) == 0)
            {
                hasVp8x = true;
                if (length >= 10)
                {
                    canvasW = readLE24(data + 4) + 1;
                    canvasH = readLE24(data + 7) + 1;
                }
            }
            else if (std::strncmp(type, "VP8 ", 4) == 0 && length >= 10 &&
                     data[3] == 0x9D && data[4] == 0x01 && data[5] == 0x2A)
            {
                canvasW = readLE16(data + 6) & 0x3FFF;
                canvasH = readLE16(data + 8) & 0x3FFF;
            }
            else if (std::strncmp(type, "VP8L", 4) == 0 && length >= 5 && data[0] == 0x2F)
            {
                const std::uint32_t bits = readLE32(data + 1);
                canvasW = (bits & 0x3FFF) + 1;
                canvasH = ((bits >> 14) & 0x3FFF) + 1;
            }
            scan = dataStart + length + (length & 1U);
        }
    }
    if (canvasW == 0 || canvasH == 0 || canvasW > 0x3FFF || canvasH > 0x3FFF)
        return false; // no decodable image chunk found

    QByteArray rebuilt = webp.left(12); // RIFF + size + WEBP
    bool iccpAppended = false;
    if (!hasVp8x)
    {
        // ICCP is only valid in the extended format: a VP8X chunk with the ICC
        // flag must precede it, and VP8X itself must be the first chunk after
        // the RIFF/WEBP header. Without this, strict decoders (Qt/libwebp)
        // reject the whole file on reload.
        QByteArray vp8x(4, '\0'); // flags byte + 3 reserved bytes
        vp8x[0] = static_cast<char>(0x20); // ICC present flag
        appendLE24(vp8x, canvasW - 1);
        appendLE24(vp8x, canvasH - 1);
        rebuilt.append(webpChunk("VP8X", vp8x));
        rebuilt.append(webpChunk("ICCP", profile));
        iccpAppended = true;
    }

    std::size_t offset = 12;
    while (offset + 8 <= static_cast<std::size_t>(webp.size()))
    {
        const char* type = webp.constData() + offset;
        const std::uint32_t length = readLE32(raw + offset + 4);
        const std::size_t dataStart = offset + 8;
        if (dataStart + length > static_cast<std::size_t>(webp.size()))
            return false;
        const std::size_t chunkEnd = dataStart + length + (length & 1U);
        const bool isIcc = std::strncmp(type, "ICCP", 4) == 0;
        const bool isVp8x = std::strncmp(type, "VP8X", 4) == 0;
        if (!isIcc)
        {
            const std::size_t begin = rebuilt.size();
            rebuilt.append(webp.constData() + offset,
                           static_cast<int>(chunkEnd - offset));
            if (isVp8x && length >= 1)
                rebuilt[static_cast<int>(begin + 8)] |= 0x20; // ICC present flag
            // ICCP goes right after VP8X (before ALPH/VP8/VP8L), per spec order.
            if (isVp8x && !iccpAppended)
            {
                rebuilt.append(webpChunk("ICCP", profile));
                iccpAppended = true;
            }
        }
        offset = chunkEnd;
    }
    if (!iccpAppended)
        rebuilt.append(webpChunk("ICCP", profile));

    const std::uint32_t riffSize = static_cast<std::uint32_t>(rebuilt.size() - 8);
    for (int i = 0; i < 4; ++i)
        rebuilt[4 + i] = static_cast<char>((riffSize >> (8 * i)) & 0xFF);
    webp = rebuilt;
    return true;
}

bool tagImageDataWithProfile(QByteArray& bytes, const QString& format,
                              const QByteArray& profile, ColorSpace space)
{
    const QByteArray resolved = profile.isEmpty() ? iccProfileFor(space) : profile;
    if (resolved.isEmpty())
        return false;

    const QString normalized = format.trimmed().toLower();
    const bool isJpeg = normalized == QLatin1String("jpeg")
                        || normalized == QLatin1String("jpg");
    if (normalized == QLatin1String("png") && looksLikePng(bytes))
        return embedIccProfileInPng(bytes, resolved);
    if (isJpeg && looksLikeJpeg(bytes))
        return embedIccProfileInJpeg(bytes, resolved);
    if (normalized == QLatin1String("webp") && looksLikeWebp(bytes))
        return embedIccProfileInWebp(bytes, resolved);
    return false;
}

bool tagImageFileWithProfile(const QString& path, const QString& format,
                             const QByteArray& profile, ColorSpace space)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QByteArray bytes = file.readAll();
    file.close();

    if (!tagImageDataWithProfile(bytes, format, profile, space))
        return false;

    // Commit atomically so a short write or a crash cannot destroy the
    // successfully exported image while tagging its metadata.
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly))
        return false;
    if (output.write(bytes) != bytes.size())
        return false;
    return output.commit();
}

bool tagImageFileWithColorSpace(const QString& path, const QString& format,
                                ColorSpace space)
{
    return tagImageFileWithProfile(path, format, {}, space);
}

} // namespace cc
