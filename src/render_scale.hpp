#pragma once

// Shared helpers for high-resolution rendering. The public scale is a
// Dezimal; rasterisation stays integer/float once the size is resolved.

#include "../include/Dezimal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace Pixel::Detail {

inline constexpr double MIN_RENDER_SCALE = 0.25;
inline constexpr double MAX_RENDER_SCALE = 4.0;

inline bool validRenderScale(const Dezimal& value) {
    if (!value.finite())
        return false;

    const double scale = value.toDouble();
    return scale >= MIN_RENDER_SCALE && scale <= MAX_RENDER_SCALE;
}

inline Dezimal clampRenderScale(const Dezimal& value) {
    if (!validRenderScale(value))
        return Dezimal(1);
    return value;
}

inline int scaledDimension(int output, const Dezimal& scale) {
    if (output <= 0 || !validRenderScale(scale))
        return 0;

    const double scaled =
        std::ceil(static_cast<double>(output) * scale.toDouble() - 1e-9);

    if (scaled >= static_cast<double>(std::numeric_limits<int>::max()))
        return std::numeric_limits<int>::max();

    return std::max(1, static_cast<int>(scaled));
}

// Area average over the internal pixels belonging to one output pixel.
// Straight ARGB channels are averaged; the compositor resolves any alpha.
inline std::uint32_t downsamplePixel(
    const std::uint32_t* source,
    unsigned int sourceWidth,
    unsigned int sourceHeight,
    unsigned int x,
    unsigned int y,
    double scale
) {
    const auto clampTo = [](int value, int low, int high) {
        return std::min(std::max(value, low), high);
    };

    const int lastX = static_cast<int>(sourceWidth) - 1;
    const int lastY = static_cast<int>(sourceHeight) - 1;

    const int x0 = clampTo(
        static_cast<int>(std::floor(static_cast<double>(x) * scale)),
        0, lastX
    );
    const int x1 = clampTo(
        static_cast<int>(std::ceil(static_cast<double>(x + 1) * scale)),
        x0 + 1, lastX + 1
    );
    const int y0 = clampTo(
        static_cast<int>(std::floor(static_cast<double>(y) * scale)),
        0, lastY
    );
    const int y1 = clampTo(
        static_cast<int>(std::ceil(static_cast<double>(y + 1) * scale)),
        y0 + 1, lastY + 1
    );

    std::uint64_t red = 0;
    std::uint64_t green = 0;
    std::uint64_t blue = 0;
    std::uint64_t alpha = 0;

    for (int row = y0; row < y1; ++row) {
        const std::uint32_t* line =
            source + static_cast<std::size_t>(row) * sourceWidth;

        for (int column = x0; column < x1; ++column) {
            const std::uint32_t color =
                line[static_cast<std::size_t>(column)];

            red += (color >> 16) & 0xFFu;
            green += (color >> 8) & 0xFFu;
            blue += color & 0xFFu;
            alpha += color >> 24;
        }
    }

    const std::uint64_t count =
        static_cast<std::uint64_t>(x1 - x0) *
        static_cast<std::uint64_t>(y1 - y0);

    return
        (static_cast<std::uint32_t>(alpha / count) << 24) |
        (static_cast<std::uint32_t>(red / count) << 16) |
        (static_cast<std::uint32_t>(green / count) << 8) |
        static_cast<std::uint32_t>(blue / count);
}

} // namespace Pixel::Detail
