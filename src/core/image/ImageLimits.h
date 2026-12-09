#pragma once

#include <QSize>
#include <QtGlobal>

namespace cc::ImageLimits {

// Um buffer ARGB neste limite ocupa cerca de 976 MiB antes de caches e dados
// codificados. Limite compartilhado: 256 megapixels por imagem.
inline constexpr qint64 kMaxPixels = 256LL * 1000LL * 1000LL;

inline bool isSupportedSize(const QSize& size)
{
    return size.width() > 0 && size.height() > 0
        && static_cast<qint64>(size.width()) * size.height() <= kMaxPixels;
}

} // namespace cc::ImageLimits
