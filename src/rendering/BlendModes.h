#pragma once

#include <QColor>
#include <QRgb>
#include <QImage>

#include <algorithm>
#include <cmath>

#include "core/layers/Layer.h"

namespace cc::blendmodes {

// ===== W3C / Photoshop blend formulas on non-premultiplied channels in [0,1] =====

inline float clamp01(float v) { return v < 0.0F ? 0.0F : (v > 1.0F ? 1.0F : v); }

inline float blendSeparableChannel(float cb, float cs, BlendMode mode)
{
    switch (mode) {
    case BlendMode::Multiply:   return cb * cs;
    case BlendMode::Screen:     return 1.0F - (1.0F - cb) * (1.0F - cs);
    case BlendMode::Overlay:
        return cb <= 0.5F ? 2.0F * cb * cs : 1.0F - 2.0F * (1.0F - cb) * (1.0F - cs);
    case BlendMode::HardLight:
        return cs <= 0.5F ? 2.0F * cb * cs : 1.0F - 2.0F * (1.0F - cb) * (1.0F - cs);
    case BlendMode::SoftLight: {
        if (cs <= 0.5F)
            return cb - (1.0F - 2.0F * cs) * cb * (1.0F - cb);
        const float d = cb <= 0.25F ? ((16.0F * cb - 12.0F) * cb + 4.0F) * cb
                                    : std::sqrt(cb);
        return cb + (2.0F * cs - 1.0F) * (d - cb);
    }
    case BlendMode::Darken:     return qMin(cb, cs);
    case BlendMode::Lighten:    return qMax(cb, cs);
    case BlendMode::Add:        return clamp01(cb + cs);
    case BlendMode::ColorDodge:
        if (cb <= 0.0F) return 0.0F;
        if (cs >= 1.0F) return 1.0F;
        return qMin(1.0F, cb / (1.0F - cs));
    case BlendMode::ColorBurn:
        if (cb >= 1.0F) return 1.0F;
        if (cs <= 0.0F) return 0.0F;
        return 1.0F - qMin(1.0F, (1.0F - cb) / cs);
    case BlendMode::Difference: return qAbs(cb - cs);
    case BlendMode::Exclusion:  return cb + cs - 2.0F * cb * cs;
    case BlendMode::LinearBurn: return clamp01(cb + cs - 1.0F);
    case BlendMode::LinearDodge:return clamp01(cb + cs);
    case BlendMode::VividLight:
        return cs <= 0.5F ? blendSeparableChannel(cb, 2.0F * cs, BlendMode::ColorBurn)
                          : blendSeparableChannel(cb, 2.0F * (cs - 0.5F), BlendMode::ColorDodge);
    case BlendMode::PinLight:
        return cs <= 0.5F ? qMin(cb, 2.0F * cs) : qMax(cb, 2.0F * (cs - 0.5F));
    case BlendMode::HardMix:
        return blendSeparableChannel(cb, cs, BlendMode::VividLight) < 0.5F ? 0.0F : 1.0F;
    default: return cs; // Normal + non-separable handled at pixel level
    }
}

inline bool isSeparableCustom(BlendMode m)
{
    switch (m) {
    case BlendMode::LinearBurn:
    case BlendMode::LinearDodge:
    case BlendMode::VividLight:
    case BlendMode::PinLight:
    case BlendMode::HardMix:
        return true;
    default: return false;
    }
}

inline bool isNonSeparableCustom(BlendMode m)
{
    switch (m) {
    case BlendMode::Hue:
    case BlendMode::Saturation:
    case BlendMode::Color:
    case BlendMode::Luminosity:
        return true;
    default: return false;
    }
}

inline bool isDarkerLighterColor(BlendMode m)
{
    return m == BlendMode::DarkerColor || m == BlendMode::LighterColor;
}

inline bool isCustomBlend(BlendMode m)
{
    return isSeparableCustom(m) || isNonSeparableCustom(m) || isDarkerLighterColor(m);
}

// ===== Non-separable helpers (W3C) =====
struct FRgb { float r, g, b; };

inline float lum(FRgb c) { return 0.3F * c.r + 0.59F * c.g + 0.11F * c.b; }
inline float sat(FRgb c)
{
    return qMax(qMax(c.r, c.g), c.b) - qMin(qMin(c.r, c.g), c.b);
}

inline FRgb clipColor(FRgb c)
{
    const float l = lum(c);
    const float n = qMin(qMin(c.r, c.g), c.b);
    const float x = qMax(qMax(c.r, c.g), c.b);
    if (n < 0.0F) {
        const float d = l - n;
        if (d > 1e-6F) {
            c.r = l + (c.r - l) * l / d;
            c.g = l + (c.g - l) * l / d;
            c.b = l + (c.b - l) * l / d;
        }
    }
    if (x > 1.0F) {
        const float d = x - l;
        if (d > 1e-6F) {
            c.r = l + (c.r - l) * (1.0F - l) / d;
            c.g = l + (c.g - l) * (1.0F - l) / d;
            c.b = l + (c.b - l) * (1.0F - l) / d;
        }
    }
    return { clamp01(c.r), clamp01(c.g), clamp01(c.b) };
}

inline FRgb setLum(FRgb c, float l)
{
    const float d = l - lum(c);
    return clipColor({ c.r + d, c.g + d, c.b + d });
}

inline FRgb setSat(FRgb c, float s)
{
    // W3C SetSat: scale min/mid/max.
    float* ch[3] = { &c.r, &c.g, &c.b };
    // sort pointers by current value
    std::sort(ch, ch + 3, [](float* a, float* b) { return *a < *b; });
    float& cmin = *ch[0];
    float& cmid = *ch[1];
    float& cmax = *ch[2];
    if (cmax > cmin) {
        cmid = (cmid - cmin) * s / (cmax - cmin);
        cmax = s;
        cmin = 0.0F;
    } else {
        cmin = cmid = cmax = 0.0F;
    }
    return c;
}

inline FRgb blendNonSeparable(FRgb cb, FRgb cs, BlendMode mode)
{
    switch (mode) {
    case BlendMode::Hue:        return setLum(setSat(cs, sat(cb)), lum(cb));
    case BlendMode::Saturation: return setLum(setSat(cb, sat(cs)), lum(cb));
    case BlendMode::Color:      return setLum(cs, lum(cb));
    case BlendMode::Luminosity: return setLum(cb, lum(cs));
    default: return cs;
    }
}

inline float pixelLuminance(QRgb px)
{
    return 0.3F * qRed(px) + 0.59F * qGreen(px) + 0.11F * qBlue(px);
}

/// Blend `source` over `backdrop` with custom `mode`. Both inputs are
/// non-premultiplied QRgb. Source-over alpha compositing + blend per W3C.
inline QRgb blendPixelCustom(QRgb backdrop, QRgb source, BlendMode mode)
{
    const float ab = qAlpha(backdrop) / 255.0F;
    const float as = qAlpha(source) / 255.0F;
    if (as <= 0.0F)
        return backdrop; // transparent source: no change
    const float ao = as + ab * (1.0F - as);
    if (ao <= 0.0F)
        return qRgba(0, 0, 0, 0);

    const FRgb cbP = { qRed(backdrop) / 255.0F, qGreen(backdrop) / 255.0F, qBlue(backdrop) / 255.0F };
    const FRgb csP = { qRed(source) / 255.0F, qGreen(source) / 255.0F, qBlue(source) / 255.0F };
    // Un-premultiply color channels are already straight in Format_ARGB32.
    const FRgb cb = ab > 0.0F ? FRgb{ cbP.r, cbP.g, cbP.b } : FRgb{ 0, 0, 0 };
    const FRgb cs = csP;

    FRgb blend;
    if (isNonSeparableCustom(mode)) {
        blend = blendNonSeparable(ab > 0.0F ? cb : FRgb{0,0,0}, cs, mode);
    } else if (mode == BlendMode::DarkerColor) {
        // per-pixel: choose darker of backdrop/source by luminance
        const float lb = pixelLuminance(backdrop);
        const float ls = pixelLuminance(source);
        const FRgb picked = (ls < lb) ? cs : cb;
        blend = picked;
    } else if (mode == BlendMode::LighterColor) {
        const float lb = pixelLuminance(backdrop);
        const float ls = pixelLuminance(source);
        const FRgb picked = (ls > lb) ? cs : cb;
        blend = picked;
    } else {
        blend = { blendSeparableChannel(cb.r, cs.r, mode),
                  blendSeparableChannel(cb.g, cs.g, mode),
                  blendSeparableChannel(cb.b, cs.b, mode) };
    }

    // W3C compositing formula (premultiplied output numerator co_o).
    const float sA = as, bA = ab;
    const float k1 = sA * (1.0F - bA);
    const float k2 = sA * bA;
    const float k3 = (1.0F - sA) * bA;
    FRgb out = { k1 * cs.r + k2 * blend.r + k3 * cb.r,
                 k1 * cs.g + k2 * blend.g + k3 * cb.g,
                 k1 * cs.b + k2 * blend.b + k3 * cb.b };
    out = { out.r / ao, out.g / ao, out.b / ao };   // un-premultiplied output
    out = clipColor(out);
    const int aOut = static_cast<int>(ao * 255.0F + 0.5F);
    return qRgba(static_cast<int>(clamp01(out.r) * 255.0F + 0.5F),
                 static_cast<int>(clamp01(out.g) * 255.0F + 0.5F),
                 static_cast<int>(clamp01(out.b) * 255.0F + 0.5F),
                 aOut);
}

/// Premultiplied-float blend of one pixel: inputs/outputs are
/// Format_ARGB32_Premultiplied QRgb values. Working straight->blend->premult
/// in float (single final rounding) avoids the double 8-bit round-trip
/// (premult->straight8->premult) that destroyed hue on low-alpha pixels
/// (fringing on cut-out/photo edges). W3C compositing numerator co is
/// already premultiplied, so no division by ao is needed.
inline QRgb blendPixelPremultiplied(QRgb backdropPm, QRgb sourcePm, BlendMode mode)
{
    const float ab = qAlpha(backdropPm) / 255.0F;
    const float as = qAlpha(sourcePm) / 255.0F;
    if (as <= 0.0F)
        return backdropPm;
    const float ao = as + ab * (1.0F - as);
    if (ao <= 0.0F)
        return qRgba(0, 0, 0, 0);
    const FRgb cb = ab > 0.0F
        ? FRgb{ (qRed(backdropPm) / 255.0F) / ab, (qGreen(backdropPm) / 255.0F) / ab,
                (qBlue(backdropPm) / 255.0F) / ab }
        : FRgb{ 0.0F, 0.0F, 0.0F };
    const FRgb cs{ (qRed(sourcePm) / 255.0F) / as, (qGreen(sourcePm) / 255.0F) / as,
                   (qBlue(sourcePm) / 255.0F) / as };

    FRgb blend;
    if (isNonSeparableCustom(mode)) {
        blend = blendNonSeparable(cb, cs, mode);
    } else if (mode == BlendMode::DarkerColor) {
        const float lb = 0.3F * cb.r + 0.59F * cb.g + 0.11F * cb.b;
        const float ls = 0.3F * cs.r + 0.59F * cs.g + 0.11F * cs.b;
        blend = (ls < lb) ? cs : cb;
    } else if (mode == BlendMode::LighterColor) {
        const float lb = 0.3F * cb.r + 0.59F * cb.g + 0.11F * cb.b;
        const float ls = 0.3F * cs.r + 0.59F * cs.g + 0.11F * cs.b;
        blend = (ls > lb) ? cs : cb;
    } else {
        blend = { blendSeparableChannel(cb.r, cs.r, mode),
                  blendSeparableChannel(cb.g, cs.g, mode),
                  blendSeparableChannel(cb.b, cs.b, mode) };
    }

    const float k1 = as * (1.0F - ab);
    const float k2 = as * ab;
    const float k3 = (1.0F - as) * ab;
    const int aOut = static_cast<int>(ao * 255.0F + 0.5F);
    auto premultByte = [&](float straightPremult) {
        const int v = static_cast<int>(clamp01(straightPremult) * 255.0F + 0.5F);
        return qMin(v, aOut); // invariante premultiplied: canal <= alfa
    };
    return qRgba(premultByte(k1 * cs.r + k2 * blend.r + k3 * cb.r),
                 premultByte(k1 * cs.g + k2 * blend.g + k3 * cb.g),
                 premultByte(k1 * cs.b + k2 * blend.b + k3 * cb.b),
                 aOut);
}

/// Full-canvas per-pixel custom blend: returns `source` custom-blended over
/// `backdrop` (premultiplied accepted; output Format_ARGB32_Premultiplied).
inline QImage blendCustomCanvas(const QImage& backdropIn, const QImage& sourceIn, BlendMode mode)
{
    const QImage backdrop = backdropIn.format() == QImage::Format_ARGB32_Premultiplied
        ? backdropIn : backdropIn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage source = sourceIn.format() == QImage::Format_ARGB32_Premultiplied
        ? sourceIn : sourceIn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // Tamanhos diferentes liam fora do buffer da source (OOB latente).
    if (backdrop.isNull() || source.size() != backdrop.size())
        return sourceIn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage out(backdrop.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const int w = backdrop.width();
    const int h = backdrop.height();
    for (int y = 0; y < h; ++y) {
        const QRgb* bRow = reinterpret_cast<const QRgb*>(backdrop.constScanLine(y));
        const QRgb* sRow = reinterpret_cast<const QRgb*>(source.constScanLine(y));
        QRgb* oRow = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x)
            oRow[x] = blendPixelPremultiplied(bRow[x], sRow[x], mode);
    }
    return out;
}

} // namespace cc::blendmodes
