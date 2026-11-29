#pragma once

// include
#include "transform.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace Pixel {

// ------------------------------------------------------------
// TRANSFORMED TARGET
// ------------------------------------------------------------

// Adapter around any pixel target (Window or Screen_). It exposes the same
// minimal interface the drawing primitives use: initialized, width, height,
// setPixel() and getPixel().
//
// Primitives draw into a small source-space RGBA image. On flush every
// destination pixel is visited once and samples that image through the
// inverse transform (bilinear). Because the output raster is walked directly,
// rotated shapes cannot develop holes, and there is no per-pixel polygon
// clipping or hash-map bookkeeping.
//
// The hot loop is deliberately integer-only:
//   - the inverse affine transform is stepped incrementally per row/column,
//   - bilinear weights and blending use fixed-point arithmetic,
//   - pixels outside the touched source rectangle are rejected before any
//     sampling or blending happens.
template <typename Target>
struct TransformedTarget {

    Target& target;
    Transform transform;

    unsigned int width;
    unsigned int height;
    bool initialized;

    TransformedTarget(Target& target, const Transform& transform)
        : target(target),
          transform(transform),
          width(static_cast<unsigned int>(target.width)),
          height(static_cast<unsigned int>(target.height)),
          initialized(target.initialized),
          sourcePixels_(acquireBuffer(
              static_cast<std::size_t>(width) * height
          )),
          minX_(width),
          minY_(height),
          maxX_(0),
          maxY_(0) {

        if constexpr (requires { target.bgColor; })
            this->transform.background = target.bgColor;
    }

    TransformedTarget(const TransformedTarget&) = delete;
    TransformedTarget& operator=(const TransformedTarget&) = delete;

    ~TransformedTarget() {
        flush();
        releaseBuffer(std::move(sourcePixels_));
    }

    bool setPixel(
        unsigned int x, unsigned int y, std::uint32_t color
    ) {
        if (!transform.active())
            return target.setPixel(x, y, color);

        if (x >= width || y >= height)
            return true;

        std::uint32_t alpha = (color >> 24) & 0xFFu;

        // RGB_* constants use 0xRRGGBB (alpha 0) and are traditionally
        // treated as opaque by this library.
        if (alpha == 0)
            alpha = 255;

        const std::uint32_t opacity = static_cast<std::uint32_t>(
            std::clamp(transform.opacity, 0.0f, 1.0f) * 255.0f + 0.5f
        );

        alpha = div255(alpha * opacity);

        if (alpha == 0)
            return true;

        const std::uint32_t source =
            (alpha << 24) | (color & 0x00FFFFFFu);

        const std::size_t index =
            static_cast<std::size_t>(y) * width + x;

        if (sourcePixels_[index] == 0)
            touched_.push_back(index);

        sourcePixels_[index] =
            sourceOver(source, sourcePixels_[index]);

        minX_ = std::min(minX_, x);
        minY_ = std::min(minY_, y);
        maxX_ = std::max(maxX_, x);
        maxY_ = std::max(maxY_, y);

        return true;
    }

    bool getPixel(
        unsigned int x, unsigned int y, std::uint32_t& color
    ) {
        if (!transform.active())
            return target.getPixel(x, y, color);

        if (x < width && y < height) {
            const std::uint32_t painted =
                sourcePixels_[static_cast<std::size_t>(y) * width + x];

            if (painted != 0) {
                color = painted;
                return true;
            }
        }

        color = transform.background;
        return true;
    }

    // Resample the source image into the real target. Called by the
    // destructor, but can be called earlier if intermediate results are
    // needed.
    void flush() {
        if (touched_.empty())
            return;

        const float radians =
            transform.rotation.z * 3.14159265358979323846f / 180.0f;

        const float cosine = std::cos(radians);
        const float sine = std::sin(radians);

        const auto inverseScale = [](float value) {
            constexpr float epsilon = 0.000001f;

            if (std::abs(value) < epsilon)
                return value < 0.0f ? -epsilon : epsilon;

            return value;
        };

        const float inverseScaleX =
            1.0f / inverseScale(transform.scale.x);
        const float inverseScaleY =
            1.0f / inverseScale(transform.scale.y);

        // source = base + destination * (ax, ay) / (bx, by).
        // Transform::apply() scales first and rotates second, so this is
        // the exact inverse: rotate back, then divide by the scale.
        const float ax = cosine * inverseScaleX;
        const float bx = sine * inverseScaleX;
        const float ay = -sine * inverseScaleY;
        const float by = cosine * inverseScaleY;

        const float pivotX = transform.pivotX;
        const float pivotY = transform.pivotY;

        const float baseX = pivotX * (1.0f - ax) - pivotY * bx;
        const float baseY = pivotY * (1.0f - by) - pivotX * ay;

        // Destination bounds of the touched source rectangle. Only the
        // four corners need the full forward transform.
        std::array<Point, 4> corners {{
            point(static_cast<float>(minX_), static_cast<float>(minY_)),
            point(static_cast<float>(maxX_ + 1), static_cast<float>(minY_)),
            point(static_cast<float>(maxX_ + 1), static_cast<float>(maxY_ + 1)),
            point(static_cast<float>(minX_), static_cast<float>(maxY_ + 1))
        }};

        float minDestX = 0.0f;
        float maxDestX = 0.0f;
        float minDestY = 0.0f;
        float maxDestY = 0.0f;

        for (std::size_t i = 0; i < corners.size(); ++i) {
            float outX = 0.0f;
            float outY = 0.0f;

            transform.apply(corners[i].x, corners[i].y, outX, outY);

            if (i == 0) {
                minDestX = maxDestX = outX;
                minDestY = maxDestY = outY;
            } else {
                minDestX = std::min(minDestX, outX);
                maxDestX = std::max(maxDestX, outX);
                minDestY = std::min(minDestY, outY);
                maxDestY = std::max(maxDestY, outY);
            }
        }

        const int firstX = std::max(0, static_cast<int>(std::floor(minDestX)));
        const int firstY = std::max(0, static_cast<int>(std::floor(minDestY)));
        const int lastX = std::min(
            static_cast<int>(width) - 1,
            static_cast<int>(std::ceil(maxDestX))
        );
        const int lastY = std::min(
            static_cast<int>(height) - 1,
            static_cast<int>(std::ceil(maxDestY))
        );

        if (firstX > lastX || firstY > lastY) {
            clearTouched();
            return;
        }

        const int sourceMinX = static_cast<int>(minX_);
        const int sourceMinY = static_cast<int>(minY_);
        const int sourceMaxX = static_cast<int>(maxX_);
        const int sourceMaxY = static_cast<int>(maxY_);

        const std::uint32_t* const source = sourcePixels_.data();
        const unsigned int bufferWidth = width;
        const unsigned int bufferHeight = height;

        const auto sample = [&](int x, int y) {
            if (static_cast<unsigned int>(x) >= bufferWidth ||
                static_cast<unsigned int>(y) >= bufferHeight)
                return std::uint32_t{0};

            return source[
                static_cast<std::size_t>(y) * bufferWidth +
                static_cast<std::size_t>(x)
            ];
        };

        const float sourceLowX =
            static_cast<float>(sourceMinX) - 0.5f;
        const float sourceHighX =
            static_cast<float>(sourceMaxX) + 2.5f;
        const float sourceLowY =
            static_cast<float>(sourceMinY) - 0.5f;
        const float sourceHighY =
            static_cast<float>(sourceMaxY) + 2.5f;

        for (int targetY = firstY; targetY <= lastY; ++targetY) {

            const float centerY =
                static_cast<float>(targetY) + 0.5f;

            // The inverse of a rectangle is a parallelogram. Intersect
            // its two x-constraints for this row instead of walking the
            // whole bounding box.
            float rowLow = -1.0e30f;
            float rowHigh = 1.0e30f;

            constrainRow(
                ax, bx, baseX, sourceLowX, sourceHighX,
                centerY, rowLow, rowHigh
            );
            constrainRow(
                ay, by, baseY, sourceLowY, sourceHighY,
                centerY, rowLow, rowHigh
            );

            if (rowLow > rowHigh)
                continue;

            const int rowFirst = std::max(
                firstX,
                static_cast<int>(std::ceil(rowLow - 1.5f))
            );
            const int rowLast = std::min(
                lastX,
                static_cast<int>(std::floor(rowHigh + 0.5f))
            );

            if (rowFirst > rowLast)
                continue;

            // Fixed-point inverse map: one integer add per coordinate and
            // per pixel, no floating point in the inner loop at all.
            const float startX =
                static_cast<float>(rowFirst) + 0.5f;

            constexpr double fixedScale = 65536.0;

            std::int64_t positionX = std::lround(
                (baseX + startX * ax + centerY * bx - 0.5) * fixedScale
            );
            std::int64_t positionY = std::lround(
                (baseY + startX * ay + centerY * by - 0.5) * fixedScale
            );

            const std::int64_t stepX = std::lround(ax * fixedScale);
            const std::int64_t stepY = std::lround(ay * fixedScale);

            for (int targetX = rowFirst; targetX <= rowLast; ++targetX) {

                // An arithmetic right shift rounds towards negative
                // infinity, exactly like floor().
                const int ix = static_cast<int>(positionX >> 16);
                const int iy = static_cast<int>(positionY >> 16);

                const unsigned int weightX =
                    static_cast<unsigned int>((positionX >> 8) & 0xFF);
                const unsigned int weightY =
                    static_cast<unsigned int>((positionY >> 8) & 0xFF);

                // Bilinear sampling reads (ix..ix+1, iy..iy+1). Nothing
                // outside the touched rectangle can contribute.
                if (ix >= sourceMinX - 1 && ix <= sourceMaxX &&
                    iy >= sourceMinY - 1 && iy <= sourceMaxY) {

                    const std::uint32_t c00 = sample(ix, iy);
                    const std::uint32_t c10 = sample(ix + 1, iy);
                    const std::uint32_t c01 = sample(ix, iy + 1);
                    const std::uint32_t c11 = sample(ix + 1, iy + 1);

                    if ((c00 | c10 | c01 | c11) != 0) {
                        const std::uint32_t top =
                            lerpPacked(c00, c10, weightX);
                        const std::uint32_t bottom =
                            lerpPacked(c01, c11, weightX);

                        const std::uint32_t sampled =
                            lerpPacked(top, bottom, weightY);

                        if ((sampled >> 24) != 0) {
                            std::uint32_t destination = 0;

                            if (target.getPixel(
                                    static_cast<unsigned int>(targetX),
                                    static_cast<unsigned int>(targetY),
                                    destination)) {
                                const std::uint32_t blended =
                                    (destination >> 24) == 0xFFu
                                        ? blendOverOpaque(sampled, destination)
                                        : sourceOver(sampled, destination);

                                target.setPixel(
                                    static_cast<unsigned int>(targetX),
                                    static_cast<unsigned int>(targetY),
                                    blended
                                );
                            }
                        }
                    }
                }

                positionX += stepX;
                positionY += stepY;
            }
        }

        clearTouched();
    }

private:

    struct Point {
        float x = 0.0f;
        float y = 0.0f;
    };

    static Point point(float x, float y) {
        return Point {x, y};
    }

    // Intersect low <= base + x * stepX + y * stepY <= high with the
    // current row interval. A zero stepX means the row is either fully
    // inside or fully outside that constraint.
    static void constrainRow(
        float stepX, float stepY, float base,
        float low, float high, float centerY,
        float& rowLow, float& rowHigh
    ) {
        const float value = base + centerY * stepY;

        if (stepX == 0.0f) {
            if (value < low || value > high) {
                rowLow = 1.0f;
                rowHigh = 0.0f;
            }
            return;
        }

        float first = (low - value) / stepX;
        float last = (high - value) / stepX;

        if (first > last)
            std::swap(first, last);

        rowLow = std::max(rowLow, first);
        rowHigh = std::min(rowHigh, last);
    }

    // Exact rounded divide by 255 for values up to 65025 (255 * 255).
    static std::uint32_t div255(std::uint32_t value) {
        const std::uint32_t rounded = value + 128u;
        return (rounded + (rounded >> 8)) >> 8;
    }

    // Reciprocals of 255 / alpha in Q16, indexed by the output alpha.
    static const std::array<std::uint32_t, 256>& reciprocals() {
        static const std::array<std::uint32_t, 256> table = [] {
            std::array<std::uint32_t, 256> values {};

            for (unsigned int i = 1; i < 256; ++i)
                values[i] = static_cast<std::uint32_t>(
                    std::lround(65536.0 * 255.0 / static_cast<double>(i))
                );

            return values;
        }();

        return table;
    }

    // Packed linear interpolation with a weight in 0..256. The two
    // 16-bit halfwords never carry into each other, so all four channels
    // can be handled in parallel.
    static std::uint32_t lerpPacked(
        std::uint32_t a, std::uint32_t b, unsigned int weight
    ) {
        const unsigned int inverse = 256u - weight;

        const std::uint32_t aEven = a & 0x00FF00FFu;
        const std::uint32_t bEven = b & 0x00FF00FFu;
        const std::uint32_t aOdd = (a >> 8) & 0x00FF00FFu;
        const std::uint32_t bOdd = (b >> 8) & 0x00FF00FFu;

        const std::uint32_t even =
            (aEven * inverse + bEven * weight) >> 8;
        const std::uint32_t odd =
            (aOdd * inverse + bOdd * weight) >> 8;

        return (even & 0x00FF00FFu) |
               ((odd & 0x00FF00FFu) << 8);
    }

    // Most targets are fully opaque. For a fixed sampled colour the whole
    // blend over an opaque pixel reduces to one 256-entry table per channel;
    // scanline order makes the cached tables hit nearly every pixel.
    struct BlendCache {
        std::uint32_t sampled = 0xFFFFFFFFu;
        std::array<std::uint8_t, 256> red {};
        std::array<std::uint8_t, 256> green {};
        std::array<std::uint8_t, 256> blue {};
    };

    static BlendCache& blendCache() {
        static thread_local BlendCache cache;
        return cache;
    }

    static std::uint32_t blendOverOpaque(
        std::uint32_t sampled, std::uint32_t destination
    ) {
        const std::uint32_t sourceAlpha = sampled >> 24;

        if (sourceAlpha == 0)
            return destination;

        if (sourceAlpha == 0xFFu)
            return sampled;

        BlendCache& cache = blendCache();

        if (cache.sampled != sampled) {
            cache.sampled = sampled;

            const std::uint32_t inverse = 255u - sourceAlpha;

            const std::uint32_t multiplyRed =
                div255(((sampled >> 16) & 0xFFu) * sourceAlpha);
            const std::uint32_t multiplyGreen =
                div255(((sampled >> 8) & 0xFFu) * sourceAlpha);
            const std::uint32_t multiplyBlue =
                div255((sampled & 0xFFu) * sourceAlpha);

            for (unsigned int value = 0; value < 256; ++value) {
                const std::uint8_t background =
                    static_cast<std::uint8_t>(div255(value * inverse));

                cache.red[value] =
                    static_cast<std::uint8_t>(multiplyRed + background);
                cache.green[value] =
                    static_cast<std::uint8_t>(multiplyGreen + background);
                cache.blue[value] =
                    static_cast<std::uint8_t>(multiplyBlue + background);
            }
        }

        return 0xFF000000u |
               (static_cast<std::uint32_t>(
                    cache.red[(destination >> 16) & 0xFFu]
                ) << 16) |
               (static_cast<std::uint32_t>(
                    cache.green[(destination >> 8) & 0xFFu]
                ) << 8) |
               static_cast<std::uint32_t>(cache.blue[destination & 0xFFu]);
    }

    // Integer source-over. Internally premultiplied; no per-channel
    // division and no floating point.
    static std::uint32_t sourceOver(
        std::uint32_t source, std::uint32_t destination
    ) {
        const std::uint32_t sourceAlpha = source >> 24;

        if (sourceAlpha == 0)
            return destination;

        if (sourceAlpha == 0xFFu)
            return source;

        const std::uint32_t destinationAlpha = destination >> 24;
        const std::uint32_t inverseSourceAlpha = 255u - sourceAlpha;

        const std::uint32_t outputAlpha =
            sourceAlpha + div255(destinationAlpha * inverseSourceAlpha);

        const std::uint32_t reciprocal = reciprocals()[outputAlpha];

        const auto channel = [&](unsigned int shift) {
            const std::uint32_t foreground =
                (source >> shift) & 0xFFu;
            const std::uint32_t background =
                (destination >> shift) & 0xFFu;

            const std::uint32_t premultiplied =
                div255(foreground * sourceAlpha) +
                div255(div255(background * destinationAlpha) *
                       inverseSourceAlpha);

            return (premultiplied * reciprocal + 32768u) >> 16;
        };

        return (outputAlpha << 24) |
               (channel(16) << 16) |
               (channel(8) << 8) |
               channel(0);
    }

    void clearTouched() {
        for (std::size_t index : touched_)
            sourcePixels_[index] = 0;

        touched_.clear();
        minX_ = width;
        minY_ = height;
        maxX_ = 0;
        maxY_ = 0;
    }

    static std::vector<std::vector<std::uint32_t>>& bufferPool() {
        static thread_local std::vector<std::vector<std::uint32_t>> pool;
        return pool;
    }

    static std::vector<std::uint32_t> acquireBuffer(std::size_t size) {
        auto& pool = bufferPool();

        if (pool.empty())
            return std::vector<std::uint32_t>(size, 0);

        // Buffers returned to the pool have been cleared by clearTouched(),
        // so there is no need to zero the whole frame here.
        auto buffer = std::move(pool.back());
        pool.pop_back();

        if (buffer.size() != size)
            buffer.assign(size, 0);

        return buffer;
    }

    static void releaseBuffer(std::vector<std::uint32_t>&& buffer) {
        bufferPool().push_back(std::move(buffer));
    }

    std::vector<std::uint32_t> sourcePixels_;
    std::vector<std::size_t> touched_;

    unsigned int minX_;
    unsigned int minY_;
    unsigned int maxX_;
    unsigned int maxY_;
};

} // namespace Pixel
