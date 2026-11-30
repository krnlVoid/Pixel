
#pragma once

#include "../../include/help.hpp"
#include "../IO/screen.hpp"
#include "../lifetime.hpp"
#include "../transform.hpp"
#include "../bind.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <climits>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace Pixel::OBJ {

// ============================================================
// CONSTANTS
// ============================================================

namespace Internal {

    inline const Dezimal PI = ::PI;
    inline const Dezimal DEG_TO_RAD = ::DEG_TO_RAD;

    constexpr unsigned int CIRCLE_POINTS = 360;

    inline const Dezimal DEFAULT_INFLUENCE = Dezimal(30);

    inline const Dezimal EPSILON = Dezimal("0.0001");

    inline bool finite(float value) {
        return std::isfinite(value);
    }

    inline bool finite(const Dezimal& value) {
        return value.finite();
    }

    template <typename Target>
    inline bool validScreen(const Target& screen) {
        if constexpr (requires { screen.state.initialized; })
            return screen.state.initialized;
        else
            return screen.initialized;
    }

    template <typename Target>
    inline int targetWidth(const Target& screen) {
        if constexpr (requires { screen.geometry.width; })
            return static_cast<int>(screen.geometry.width);
        else
            return static_cast<int>(screen.width);
    }

    template <typename Target>
    inline int targetHeight(const Target& screen) {
        if constexpr (requires { screen.geometry.height; })
            return static_cast<int>(screen.geometry.height);
        else
            return static_cast<int>(screen.height);
    }

    // Source-over for packed 0xAARRGGBB colours with an extra coverage
    // multiplier (0..255). Legacy RGB_* colours have a zero alpha byte and
    // are treated as opaque, matching setPixel() on every raster target.
    inline std::uint32_t sourceOverCoverage(
        std::uint32_t background,
        std::uint32_t foreground,
        unsigned int coverage
    ) {
        if (coverage == 0)
            return background;

        std::uint32_t sourceAlpha = (foreground >> 24) & 0xFFu;

        if (sourceAlpha == 0)
            sourceAlpha = 255u;

        sourceAlpha = sourceAlpha * coverage / 255u;

        if (sourceAlpha == 0)
            return background;

        const std::uint32_t destinationAlpha =
            (background >> 24) & 0xFFu;

        const std::uint32_t outputAlpha =
            sourceAlpha +
            destinationAlpha * (255u - sourceAlpha) / 255u;

        if (outputAlpha == 0)
            return 0;

        const auto channel = [&](unsigned int shift) {
            const std::uint32_t premultiplied =
                ((foreground >> shift) & 0xFFu) * sourceAlpha +
                ((background >> shift) & 0xFFu) * destinationAlpha *
                    (255u - sourceAlpha) / 255u;

            return std::min(
                255u,
                (premultiplied + outputAlpha / 2u) / outputAlpha
            );
        };

        return (outputAlpha << 24) |
               (channel(16) << 16) |
               (channel(8) << 8) |
               channel(0);
    }

}

// ============================================================
// OBJECT
// ============================================================

struct Object {

    struct Bounds {
        unsigned int x = 0;
        unsigned int y = 0;
        unsigned int width = 0;
        unsigned int height = 0;
    } bounds;

    struct Appearance {
        uint32_t color = Color::RGB_WHITE;
    } appearance;
};

// ============================================================
// SHAPE
// ============================================================

struct Shape : public Pixel::LifetimeToken,
               public Pixel::Bindable<Shape> {

    // Circle point state is shared by the rounded/circle rasterisers.
    struct CirclePoint {
        unsigned int id = 0;

        Dezimal radius = -1;
        Dezimal baseRadius = -1;
        Dezimal targetRadius = -1;
        Dezimal lastRenderedRadius = -1;

        // 0 = use global circle influence
        unsigned int influence = 0;
    };

    struct Point {
        Dezimal x = 0;
        Dezimal y = 0;
        Dezimal radius = 0;
    };

    struct Bounds {
        unsigned int x = 0;
        unsigned int y = 0;
        unsigned int width = 0;
        unsigned int height = 0;
    } bounds;

    struct Style {
        uint32_t color = Color::RGB_WHITE;
        bool isFilled = true;
        bool smooth = false;       // antialiasing only
        bool smoothResize = false; // opt-in for resize scaling
    } style;

    struct Motion {
        Pixel::Rotation rotation;
        Pixel::Scale scale;
        Dezimal opacity = 1;
    } motion;

    // Structured API: everything shape-related sits under Shape::... .
    // Implementations live in structured_api.hpp so the raster functions can
    // be declared first and the old free-function API stays untouched.
    struct Draw {
        template <typename Target>
        static bool rectangle(Target&, const Shape&, uint32_t color);

        template <typename Target>
        static bool rectangle(Target&, const Shape&);

        template <typename Target>
        static bool circle(Target&, Shape&);

        template <typename Target>
        static bool polygon(Target&, const Shape&);

        template <typename Target>
        static bool rounded(Target&, Shape&);

        template <typename Target>
        static bool line(
            Target&, int x1, int y1, int x2, int y2, uint32_t color
        );
    };

    struct Circle {
        static bool initialize(Shape&);
        static bool reset(Shape&);
        static bool update(Shape&);

        static bool deform(
            Shape&, unsigned int point,
            const Dezimal& radius, unsigned int influence
        );

        template <typename T>
        static bool deform(
            Shape&, unsigned int point, T radius, unsigned int influence
        );
    };

    struct Polygon {
        static bool regular(
            Shape&,
            std::size_t sides,
            const Dezimal& radius = Dezimal("0.5"),
            const Dezimal& startAngleDeg = Dezimal(-90)
        );
    };

    // `smooth` is antialiasing only; `smoothResize` changes geometry when the
    // target grows. The explicit names below remove that ambiguity.
    struct Rendering {
        static bool antialiasing(const Shape&);
        static void setAntialiasing(Shape&, bool);
        static bool resizesSmoothly(const Shape&);
        static void setResizeSmoothly(Shape&, bool);
    };

    struct Geometry {
        std::vector<Point> bodyCorner;
        std::array<CirclePoint, 360> corner{};

        // Arbitrary polygon vertices in normalised coordinates (0..1)
        // relative to bounds. Keeping them relative makes position/size
        // animation and Frame geometry work without rewriting the points.
        // Point::radius is unused here; it belongs to rounded corners.
        std::vector<Point> polygon;

        // Default deformation influence.
        unsigned int circleInfluence = 30;

        // Dimensions for which the circle corner radii were initialised.
        // A change invalidates the stored base/target radii.
        unsigned int circleRadiusWidth = 0;
        unsigned int circleRadiusHeight = 0;
    } geometry;

    Pixel::Transform transform() const {
        Pixel::Transform result;

        result.rotation = motion.rotation;
        result.scale = motion.scale;
        result.opacity = motion.opacity;

        if (!geometry.polygon.empty()) {
            // Normalised vertices become absolute through the current
            // bounds, so the pivot follows a moved or resized polygon.
            Dezimal sumX = 0;
            Dezimal sumY = 0;
            std::size_t valid = 0;

            for (const auto& point : geometry.polygon) {
                if (!Internal::finite(point.x) ||
                    !Internal::finite(point.y))
                    continue;

                sumX += point.x;
                sumY += point.y;
                ++valid;
            }

            if (valid > 0) {
                const Dezimal inv = Dezimal(1) / Dezimal(valid);
                result.pivotX =
                    Dezimal(bounds.x) + sumX * inv * Dezimal(bounds.width);
                result.pivotY =
                    Dezimal(bounds.y) + sumY * inv * Dezimal(bounds.height);
            } else {
                result.pivotX =
                    Dezimal(bounds.x) + Dezimal(bounds.width) / 2;
                result.pivotY =
                    Dezimal(bounds.y) + Dezimal(bounds.height) / 2;
            }
        } else if (!geometry.bodyCorner.empty()) {
            Dezimal sumX = 0;
            Dezimal sumY = 0;

            for (const auto& point : geometry.bodyCorner) {
                sumX += point.x;
                sumY += point.y;
            }

            result.pivotX = sumX / Dezimal(geometry.bodyCorner.size());
            result.pivotY = sumY / Dezimal(geometry.bodyCorner.size());
        } else {
            result.pivotX = Dezimal(bounds.x) + Dezimal(bounds.width) / 2;
            result.pivotY = Dezimal(bounds.y) + Dezimal(bounds.height) / 2;
        }

        return result;
    }
};

// ============================================================
// HELP
// ============================================================

namespace Help {

    inline std::vector<Object> objects;

    // --------------------------------------------------------
    // Render objects
    // --------------------------------------------------------

    inline bool render(_Screen::Screen_& screen) {

        if (!screen.state.initialized)
            return false;

        for (const auto& rect : objects) {

            if (rect.bounds.width == 0 || rect.bounds.height == 0)
                continue;

            for (uint64_t y = 0; y < rect.bounds.height; ++y) {

                for (uint64_t x = 0; x < rect.bounds.width; ++x) {

                    const uint64_t px =
                        static_cast<uint64_t>(rect.bounds.x) + x;

                    const uint64_t py =
                        static_cast<uint64_t>(rect.bounds.y) + y;

                    if (px > UINT_MAX || py > UINT_MAX)
                        continue;

                    if (!screen.setPixel(
                        static_cast<unsigned int>(px),
                        static_cast<unsigned int>(py),
                        rect.appearance.color
                    )) {
                        return false;
                    }
                }
            }
        }

        return true;
    }

    // --------------------------------------------------------
    // Fill polygon
    // --------------------------------------------------------

    template <typename Target>
    inline bool fillPolygon(
        Target& screen,
        const std::vector<std::pair<int, int>>& points,
        uint32_t color
    ) {

        if (!Internal::validScreen(screen) || points.size() < 3)
            return false;

        int minY = points[0].second;
        int maxY = points[0].second;

        for (const auto& p : points) {

            minY = std::min(minY, p.second);
            maxY = std::max(maxY, p.second);
        }

        std::vector<double> intersections;

        intersections.reserve(points.size());

        for (int64_t y = minY; y <= maxY; ++y) {

            intersections.clear();

            for (size_t i = 0; i < points.size(); ++i) {

                const auto& a = points[i];
                const auto& b = points[(i + 1) % points.size()];

                if (a.second == b.second)
                    continue;

                if (y < std::min(a.second, b.second) ||
                    y >= std::max(a.second, b.second))
                    continue;

                const double t =
                    static_cast<double>(y - a.second) /
                    static_cast<double>(b.second - a.second);

                const double x =
                    static_cast<double>(a.first) +
                    t * static_cast<double>(b.first - a.first);

                intersections.push_back(x);
            }

            std::sort(
                intersections.begin(),
                intersections.end()
            );

            for (
                size_t i = 0;
                i + 1 < intersections.size();
                i += 2
            ) {

                const int64_t startX =
                    static_cast<int64_t>(
                        std::ceil(intersections[i])
                    );

                const int64_t endX =
                    static_cast<int64_t>(
                        std::floor(intersections[i + 1])
                    );

                for (int64_t x = startX; x <= endX; ++x) {

                    if (x < 0 || y < 0 ||
                        x > UINT_MAX || y > UINT_MAX)
                        continue;

                    if (!screen.setPixel(
                        static_cast<unsigned int>(x),
                        static_cast<unsigned int>(y),
                        color
                    )) {
                        return false;
                    }
                }
            }
        }

        return true;
    }

}

// ============================================================
// RECTANGLE
// ============================================================

template <typename Target>
inline bool rectangle(
    Target& screen,
    const Shape& shape,
    uint32_t color
) {

    if (!Internal::validScreen(screen))
        return false;

    if (shape.bounds.width == 0 || shape.bounds.height == 0)
        return false;

    const uint64_t x1 = shape.bounds.x;
    const uint64_t y1 = shape.bounds.y;

    const uint64_t x2 = x1 + shape.bounds.width - 1;
    const uint64_t y2 = y1 + shape.bounds.height - 1;

    if (shape.style.isFilled) {

        for (uint64_t y = y1; y <= y2; ++y) {

            for (uint64_t x = x1; x <= x2; ++x) {

                if (x > UINT_MAX || y > UINT_MAX)
                    continue;

                if (!screen.setPixel(
                    static_cast<unsigned int>(x),
                    static_cast<unsigned int>(y),
                    color
                )) {
                    return false;
                }
            }
        }

    } else {

        for (uint64_t x = x1; x <= x2; ++x) {

            if (x > UINT_MAX)
                continue;

            if (y1 <= UINT_MAX) {

                if (!screen.setPixel(
                    static_cast<unsigned int>(x),
                    static_cast<unsigned int>(y1),
                    color
                )) {
                    return false;
                }
            }

            if (y2 <= UINT_MAX && y2 != y1) {

                if (!screen.setPixel(
                    static_cast<unsigned int>(x),
                    static_cast<unsigned int>(y2),
                    color
                )) {
                    return false;
                }
            }
        }

        for (uint64_t y = y1; y <= y2; ++y) {

            if (y > UINT_MAX)
                continue;

            if (x1 <= UINT_MAX) {

                if (!screen.setPixel(
                    static_cast<unsigned int>(x1),
                    static_cast<unsigned int>(y),
                    color
                )) {
                    return false;
                }
            }

            if (x2 <= UINT_MAX && x2 != x1) {

                if (!screen.setPixel(
                    static_cast<unsigned int>(x2),
                    static_cast<unsigned int>(y),
                    color
                )) {
                    return false;
                }
            }
        }
    }

    return true;
}

template <typename Target>
inline bool rectangle(Target& screen, const Shape& shape) {
    return rectangle(screen, shape, shape.style.color);
}

// ============================================================
// LINE - BRESENHAM
// ============================================================

template <typename Target>
inline bool line(
    Target& screen,
    int x1,
    int y1,
    int x2,
    int y2,
    uint32_t color
) {

    if (!Internal::validScreen(screen))
        return false;

    int64_t dx = std::abs(
        static_cast<int64_t>(x2) - x1
    );

    int64_t dy = std::abs(
        static_cast<int64_t>(y2) - y1
    );

    const int64_t sx = x1 < x2 ? 1 : -1;
    const int64_t sy = y1 < y2 ? 1 : -1;

    int64_t error = dx - dy;

    int64_t x = x1;
    int64_t y = y1;

    while (true) {

        if (x >= 0 && y >= 0 &&
            x <= UINT_MAX && y <= UINT_MAX) {

            if (!screen.setPixel(
                static_cast<unsigned int>(x),
                static_cast<unsigned int>(y),
                color
            )) {
                return false;
            }
        }

        if (x == x2 && y == y2)
            break;

        const int64_t error2 = error * 2;

        if (error2 > -dy) {
            error -= dy;
            x += sx;
        }

        if (error2 < dx) {
            error += dx;
            y += sy;
        }
    }

    return true;
}

// ============================================================
// GENERIC POLYGON RASTERISER
// ============================================================

namespace Internal {

    struct RasterPoint {
        double x = 0.0;
        double y = 0.0;
    };

    // Shared scanline rasteriser for rounded() and polygon(). The input
    // vertices are absolute coordinates; sharp fill, outline and 4x4
    // supersampled coverage all live here so both primitives agree.
    template <typename Target>
    inline bool rasterizePolygon(
        Target& screen,
        const std::vector<RasterPoint>& polygon,
        const Shape& shape
    ) {
        if (!validScreen(screen))
            return false;

        // A few unusable vertices must not throw away the whole polygon.
        // Drop only non-finite/out-of-range points and render with whatever
        // is left as long as a shape can still be formed.
        std::vector<RasterPoint> usable;
        usable.reserve(polygon.size());

        for (const auto& p : polygon) {
            // Extreme coordinates cannot be rasterised safely; drop only
            // those vertices and keep a usable polygon from the remainder.
            if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
                p.x < INT_MIN || p.x > INT_MAX ||
                p.y < INT_MIN || p.y > INT_MAX)
                continue;

            usable.push_back({p.x, p.y});
        }

        if (usable.size() < 3)
            return false;

        double minX = usable[0].x;
        double maxX = usable[0].x;
        double minY = usable[0].y;
        double maxY = usable[0].y;

        for (const auto& p : usable) {
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y);
            maxY = std::max(maxY, p.y);
        }

        std::vector<std::pair<int, int>> integerPoints;
        integerPoints.reserve(usable.size());

        for (const auto& p : usable) {
            integerPoints.emplace_back(
                static_cast<int>(std::round(p.x)),
                static_cast<int>(std::round(p.y))
            );
        }

        if (!shape.style.smooth) {
            if (shape.style.isFilled &&
                !Help::fillPolygon(
                    screen, integerPoints, shape.style.color
                ))
                return false;

            for (std::size_t i = 0; i < integerPoints.size(); ++i) {
                const auto& a = integerPoints[i];
                const auto& b =
                    integerPoints[(i + 1) % integerPoints.size()];

                if (!line(
                    screen,
                    a.first, a.second,
                    b.first, b.second,
                    shape.style.color
                ))
                    return false;
            }

            return true;
        }

        // Smooth rendering: 4x4 scanline supersampling.
        constexpr int SAMPLES = 4;
        constexpr int TOTAL = SAMPLES * SAMPLES;

        // Keep bounds in 64-bit until they are clipped to the raster; an
        // early int cast overflowed near INT_MIN/INT_MAX.
        const int64_t screenWidth =
            static_cast<int64_t>(Internal::targetWidth(screen));
        const int64_t screenHeight =
            static_cast<int64_t>(Internal::targetHeight(screen));

        if (screenWidth == 0 || screenHeight == 0)
            return true;

        const int64_t startX = std::max<int64_t>(
            0,
            static_cast<int64_t>(std::floor(minX - 1.0))
        );
        const int64_t endX = std::min<int64_t>(
            screenWidth - 1,
            static_cast<int64_t>(std::ceil(maxX + 1.0))
        );
        const int64_t startY = std::max<int64_t>(
            0,
            static_cast<int64_t>(std::floor(minY - 1.0))
        );
        const int64_t endY = std::min<int64_t>(
            screenHeight - 1,
            static_cast<int64_t>(std::ceil(maxY + 1.0))
        );

        if (startX > endX || startY > endY)
            return true;

        const std::size_t width =
            static_cast<std::size_t>(endX - startX + 1);
        const std::size_t height =
            static_cast<std::size_t>(endY - startY + 1);

        if (width == 0 || height == 0 ||
            width > std::numeric_limits<std::size_t>::max() / height)
            return false;

        std::vector<unsigned char> coverage(width * height, 0);
        std::vector<double> intersections;
        intersections.reserve(usable.size());

        // One hit per subsample, even where several edges meet at a corner.
        std::vector<std::uint64_t> sampleStamp;
        if (!shape.style.isFilled)
            sampleStamp.assign(width * height, 0);

        std::uint64_t sampleId = 0;

        for (int64_t y = startY; y <= endY; ++y) {
            for (int sy = 0; sy < SAMPLES; ++sy) {
                const double sampleY =
                    static_cast<double>(y) +
                    (sy + 0.5) / SAMPLES;

                ++sampleId;

                intersections.clear();

                for (std::size_t i = 0; i < usable.size(); ++i) {
                    const auto& a = usable[i];
                    const auto& b =
                        usable[(i + 1) % usable.size()];

                    if ((a.y <= sampleY && b.y > sampleY) ||
                        (b.y <= sampleY && a.y > sampleY)) {

                        const double t =
                            (sampleY - a.y) / (b.y - a.y);

                        intersections.push_back(
                            a.x + t * (b.x - a.x)
                        );
                    }
                }

                std::sort(
                    intersections.begin(),
                    intersections.end()
                );

                if (shape.style.isFilled) {
                    for (std::size_t i = 0;
                         i + 1 < intersections.size(); i += 2) {

                        const double left = intersections[i];
                        const double right = intersections[i + 1];

                        const int64_t firstX = std::max<int64_t>(
                            startX,
                            static_cast<int64_t>(std::floor(left))
                        );
                        const int64_t lastX = std::min<int64_t>(
                            endX,
                            static_cast<int64_t>(std::ceil(right))
                        );

                        for (int64_t x = firstX; x <= lastX; ++x) {
                            for (int sx = 0; sx < SAMPLES; ++sx) {
                                const double sampleX =
                                    static_cast<double>(x) +
                                    (sx + 0.5) / SAMPLES;

                                if (sampleX >= left &&
                                    sampleX < right) {

                                    const std::size_t index =
                                        static_cast<std::size_t>(
                                            y - startY
                                        ) * width +
                                        static_cast<std::size_t>(
                                            x - startX
                                        );

                                    ++coverage[index];
                                }
                            }
                        }
                    }
                } else {
                    for (std::size_t i = 0; i < usable.size(); ++i) {
                        const auto& a = usable[i];
                        const auto& b =
                            usable[(i + 1) % usable.size()];

                        const double dx = b.x - a.x;
                        const double dy = b.y - a.y;
                        const double len2 = dx * dx + dy * dy;

                        const double edgeMinX =
                            std::min(a.x, b.x) - 1.0;
                        const double edgeMaxX =
                            std::max(a.x, b.x) + 1.0;

                        if (sampleY < std::min(a.y, b.y) - 1.0 ||
                            sampleY > std::max(a.y, b.y) + 1.0)
                            continue;

                        const int64_t firstX = std::max<int64_t>(
                            startX,
                            static_cast<int64_t>(
                                std::floor(edgeMinX)
                            )
                        );
                        const int64_t lastX = std::min<int64_t>(
                            endX,
                            static_cast<int64_t>(
                                std::ceil(edgeMaxX)
                            )
                        );

                        for (int64_t x = firstX; x <= lastX; ++x) {
                            for (int sx = 0; sx < SAMPLES; ++sx) {
                                const double sampleX =
                                    static_cast<double>(x) +
                                    (sx + 0.5) / SAMPLES;

                                double t = 0.0;

                                if (len2 > 0.0) {
                                    t = ((sampleX - a.x) * dx +
                                         (sampleY - a.y) * dy) / len2;
                                    t = std::clamp(t, 0.0, 1.0);
                                }

                                const double ex = a.x + t * dx;
                                const double ey = a.y + t * dy;
                                const double ddx = sampleX - ex;
                                const double ddy = sampleY - ey;

                                if (ddx * ddx + ddy * ddy <= 0.25) {
                                    const std::size_t index =
                                        static_cast<std::size_t>(
                                            y - startY
                                        ) * width +
                                        static_cast<std::size_t>(
                                            x - startX
                                        );

                                    if (sampleStamp[index] != sampleId) {
                                        sampleStamp[index] = sampleId;
                                        ++coverage[index];
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        auto blend = [](
            uint32_t background,
            uint32_t foreground,
            double alpha
        ) -> uint32_t {
            const unsigned int covered = static_cast<unsigned int>(
                std::clamp(
                    std::lround(alpha * 255.0),
                    0L,
                    255L
                )
            );

            return sourceOverCoverage(
                background, foreground, covered
            );
        };

        for (int64_t y = startY; y <= endY; ++y) {
            for (int64_t x = startX; x <= endX; ++x) {
                const std::size_t index =
                    static_cast<std::size_t>(y - startY) * width +
                    static_cast<std::size_t>(x - startX);

                const unsigned int covered = coverage[index];

                if (covered == 0)
                    continue;

                uint32_t background = 0;

                if (!screen.getPixel(
                    static_cast<unsigned int>(x),
                    static_cast<unsigned int>(y),
                    background
                ))
                    return false;

                const double alpha =
                    static_cast<double>(covered) / TOTAL;

                if (!screen.setPixel(
                    static_cast<unsigned int>(x),
                    static_cast<unsigned int>(y),
                    blend(background, shape.style.color, alpha)
                ))
                    return false;
            }
        }

        return true;
    }

} // namespace Internal

// ============================================================
// INITIALIZE CIRCLE
// ============================================================

inline bool initializeCircle(Shape& shape) {

    if (shape.bounds.width == 0 || shape.bounds.height == 0)
        return false;

    const Dezimal baseRadius =
        (Dezimal(std::min(shape.bounds.width, shape.bounds.height)) - 1) / 2;

    // Radii are expressed relative to the shape size. On a size change the
    // old base/target values no longer describe the new circle, so rebuild
    // them before the usual "first render" detection below runs.
    if (shape.geometry.circleRadiusWidth != 0 &&
        (shape.geometry.circleRadiusWidth != shape.bounds.width ||
         shape.geometry.circleRadiusHeight != shape.bounds.height)) {

        for (auto& point : shape.geometry.corner) {
            point.radius = baseRadius;
            point.baseRadius = baseRadius;
            point.targetRadius = baseRadius;
            point.lastRenderedRadius = baseRadius;
        }
    }

    shape.geometry.circleRadiusWidth = shape.bounds.width;
    shape.geometry.circleRadiusHeight = shape.bounds.height;

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.geometry.corner[i];

        point.id = i + 1;

        if (!Internal::finite(point.baseRadius) ||
            point.baseRadius < 0.0f) {

            point.baseRadius = baseRadius;

            // Detect values manually set before first render
            if (Internal::finite(point.radius) &&
                point.radius >= 0.0f &&
                abs(point.radius - baseRadius) >
                    Internal::EPSILON) {

                point.targetRadius = point.radius;

            } else {

                point.targetRadius = baseRadius;
            }

            point.lastRenderedRadius = point.radius;
        }

        if (!Internal::finite(point.targetRadius) ||
            point.targetRadius < 0.0f) {

            point.targetRadius = point.baseRadius;
        }
    }

    return true;
}

// ============================================================
// AUTOMATIC CIRCLE DEFORMATION
// ============================================================

inline bool updateCircleDeformation(Shape& shape) {

    if (!initializeCircle(shape))
        return false;

    // --------------------------------------------------------
    // Detect manually changed radii
    // --------------------------------------------------------

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.geometry.corner[i];

        if (!Internal::finite(point.radius) ||
            point.radius < 0.0f)
            continue;

        if (point.lastRenderedRadius < 0.0f) {

            // First render: initial manual values were
            // already captured by initializeCircle().
            continue;
        }

        if (abs(
            point.radius - point.lastRenderedRadius
        ) > Internal::EPSILON) {

            // User changed radius directly!
            point.targetRadius = point.radius;
        }
    }

    // Without any changed radius the neighbour loop below would only
    // reapply the base radius. Skip the quadratic work in that common case.
    bool anyDeformation = false;

    for (unsigned int i = 0; i < 360; ++i) {
        const auto& point = shape.geometry.corner[i];

        if (abs(point.targetRadius - point.baseRadius) >
            Internal::EPSILON) {
            anyDeformation = true;
            break;
        }
    }

    if (!anyDeformation) {
        for (unsigned int i = 0; i < 360; ++i) {
            auto& point = shape.geometry.corner[i];

            point.radius = point.baseRadius;
            point.lastRenderedRadius = point.baseRadius;
        }

        return true;
    }

    // --------------------------------------------------------
    // Calculate deformation
    // --------------------------------------------------------

    std::array<Dezimal, 360> result{};
    std::array<double, 360> difference{};

    // Resolve decimal deltas once. The quadratic neighbour loop only needs
    // floating-point precision for the cosine weights.
    for (unsigned int j = 0; j < 360; ++j) {
        const auto& source = shape.geometry.corner[j];
        const Dezimal delta =
            source.targetRadius - source.baseRadius;

        difference[j] = abs(delta) < Internal::EPSILON
            ? 0.0
            : delta.toDouble();
    }

    const double pi = Internal::PI.toDouble();

    for (unsigned int i = 0; i < 360; ++i) {

        double radius = shape.geometry.corner[i].baseRadius.toDouble();

        // Every changed point influences its neighbors
        for (unsigned int j = 0; j < 360; ++j) {

            if (difference[j] == 0.0)
                continue;

            const auto& source = shape.geometry.corner[j];

            const unsigned int influence =
                source.influence == 0
                    ? shape.geometry.circleInfluence
                    : source.influence;

            if (influence == 0)
                continue;

            int distance = std::abs(
                static_cast<int>(i) -
                static_cast<int>(j)
            );

            distance = std::min(
                distance,
                360 - distance
            );

            if (distance > static_cast<int>(influence))
                continue;

            const double t =
                static_cast<double>(distance) /
                static_cast<double>(influence);

            // Cosine interpolation
            const double strength =
                0.5 + 0.5 * std::cos(pi * t);

            radius += difference[j] * strength;
        }

        result[i] = Dezimal(std::max(0.0, radius));
    }

    // --------------------------------------------------------
    // Apply calculated radii
    // --------------------------------------------------------

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.geometry.corner[i];

        point.radius = result[i];

        point.lastRenderedRadius = result[i];
    }

    return true;
}

// ============================================================
// RESET CIRCLE
// ============================================================

inline bool resetCircle(Shape& shape) {

    if (shape.bounds.width == 0 || shape.bounds.height == 0)
        return false;

    const Dezimal radius =
        (Dezimal(std::min(shape.bounds.width, shape.bounds.height)) - 1) / 2;

    shape.geometry.circleRadiusWidth = shape.bounds.width;
    shape.geometry.circleRadiusHeight = shape.bounds.height;

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.geometry.corner[i];

        point.id = i + 1;

        point.radius = radius;
        point.baseRadius = radius;
        point.targetRadius = radius;
        point.lastRenderedRadius = radius;
    }

    return true;
}

// ============================================================
// DEFORM CIRCLE - OPTIONAL MANUAL API
// ============================================================

inline bool deformCircle(
    Shape& shape,
    unsigned int point,
    const Dezimal& newRadius,
    unsigned int influence
) {

    if (point < 1 || point > 360)
        return false;

    if (!Internal::finite(newRadius) || newRadius < 0)
        return false;

    if (!initializeCircle(shape))
        return false;

    auto& p = shape.geometry.corner[point - 1];

    p.radius = newRadius;
    p.targetRadius = newRadius;
    p.influence = std::min(influence, 180u);

    return true;
}

// Plain numeric radii stay source-compatible; non-finite floats are rejected
// before the implicit conversion to Dezimal can throw.
template <
    typename T,
    std::enable_if_t<std::is_arithmetic_v<T>, int> = 0
>
inline bool deformCircle(
    Shape& shape,
    unsigned int point,
    T newRadius,
    unsigned int influence
) {
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(newRadius))
            return false;
    }

    return deformCircle(shape, point, Dezimal(newRadius), influence);
}

// ============================================================
// CIRCLE
// ============================================================

template <typename Target>
inline bool circle(
    Target& screen,
    Shape& shape
) {
    if (!Internal::validScreen(screen))
        return false;

    if (shape.bounds.width == 0 || shape.bounds.height == 0)
        return false;

    if (!updateCircleDeformation(shape))
        return false;

    const double centerX = (
        Dezimal(shape.bounds.x) + Dezimal(shape.bounds.width - 1) / 2
    ).toDouble();

    const double centerY = (
        Dezimal(shape.bounds.y) + Dezimal(shape.bounds.height - 1) / 2
    ).toDouble();

    constexpr int POINT_COUNT = 360;
    const double step = Internal::PI.toDouble() / 180.0;

    std::vector<std::pair<double, double>> polygon;
    polygon.reserve(POINT_COUNT);

    std::vector<std::pair<int, int>> integerPoints;
    integerPoints.reserve(POINT_COUNT);

    double minX = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();

    for (int i = 0; i < POINT_COUNT; ++i) {
        const double angle = static_cast<double>(i) * step;
        const double radius = shape.geometry.corner[i].radius.toDouble();

        const double px = centerX + std::sin(angle) * radius;
        const double py = centerY - std::cos(angle) * radius;

        if (!std::isfinite(px) || !std::isfinite(py))
            return false;

        if (px < INT_MIN || px > INT_MAX ||
            py < INT_MIN || py > INT_MAX)
            return false;

        polygon.emplace_back(px, py);

        integerPoints.emplace_back(
            static_cast<int>(std::round(px)),
            static_cast<int>(std::round(py))
        );

        minX = std::min(minX, px);
        maxX = std::max(maxX, px);
        minY = std::min(minY, py);
        maxY = std::max(maxY, py);
    }

    // --------------------------------------------------------
    // Normal rendering
    // --------------------------------------------------------

    if (!shape.style.smooth) {
        if (shape.style.isFilled) {
            if (!Help::fillPolygon(
                screen,
                integerPoints,
                shape.style.color
            ))
                return false;
        }

        for (int i = 0; i < POINT_COUNT; ++i) {
            const auto& a = integerPoints[i];
            const auto& b = integerPoints[(i + 1) % POINT_COUNT];

            if (!line(
                screen,
                a.first, a.second,
                b.first, b.second,
                shape.style.color
            ))
                return false;
        }

        return true;
    }

    // --------------------------------------------------------
    // Fast antialiasing
    // --------------------------------------------------------

    constexpr int SAMPLES = 4;
    constexpr int TOTAL = SAMPLES * SAMPLES;

    // Compute in 64-bit and clip to the raster before narrowing: the
    // polygon coordinates may sit at INT_MIN/INT_MAX, where the old int
    // casts overflowed.
    const int64_t screenWidth =
        static_cast<int64_t>(Internal::targetWidth(screen));
    const int64_t screenHeight =
        static_cast<int64_t>(Internal::targetHeight(screen));

    if (screenWidth == 0 || screenHeight == 0)
        return true;

    const int64_t startY = std::max<int64_t>(
        0,
        static_cast<int64_t>(std::floor(minY - 1.0))
    );
    const int64_t endY = std::min<int64_t>(
        screenHeight - 1,
        static_cast<int64_t>(std::ceil(maxY + 1.0))
    );

    const int64_t startX = std::max<int64_t>(
        0,
        static_cast<int64_t>(std::floor(minX - 1.0))
    );
    const int64_t endX = std::min<int64_t>(
        screenWidth - 1,
        static_cast<int64_t>(std::ceil(maxX + 1.0))
    );

    if (startX > endX || startY > endY)
        return true;

    std::vector<double> intersections;
    intersections.reserve(POINT_COUNT);

    auto blend = [](
        uint32_t bg, uint32_t fg, double alpha
    ) {
        const unsigned int coverage = static_cast<unsigned int>(
            std::clamp(
                std::lround(alpha * 255.0),
                0L,
                255L
            )
        );

        return Internal::sourceOverCoverage(bg, fg, coverage);
    };

    auto inside = [](double x, const std::vector<double>& spans) {
        for (size_t i = 0; i + 1 < spans.size(); i += 2) {
            if (x >= spans[i] && x < spans[i + 1])
                return true;
        }
        return false;
    };

    // Per-pixel coverage buffer.
    const size_t width =
        static_cast<size_t>(endX - startX + 1);

    const size_t height =
        static_cast<size_t>(endY - startY + 1);

    if (width == 0 || height == 0 ||
        width > std::numeric_limits<size_t>::max() / height)
        return false;

    std::vector<unsigned char> coverage(width * height, 0);

    // Only edges within half a pixel of a scanline can contribute to an
    // outline sample. Bucket them once instead of scanning all 360 edges
    // for every subsample.
    std::vector<std::vector<int>> outlineEdges;

    if (!shape.style.isFilled) {
        const int64_t rowCount = endY - startY + 1;

        outlineEdges.resize(static_cast<std::size_t>(rowCount));

        for (int i = 0; i < POINT_COUNT; ++i) {
            const auto& a = polygon[i];
            const auto& b = polygon[(i + 1) % POINT_COUNT];

            const int64_t firstRow = std::max<int64_t>(
                0,
                static_cast<int64_t>(
                    std::floor(std::min(a.second, b.second) - 0.5)
                ) - startY
            );

            const int64_t lastRow = std::min<int64_t>(
                rowCount - 1,
                static_cast<int64_t>(
                    std::ceil(std::max(a.second, b.second) + 0.5)
                ) - startY
            );

            for (int64_t row = firstRow; row <= lastRow; ++row)
                outlineEdges[static_cast<std::size_t>(row)].push_back(i);
        }
    }

    if (shape.style.isFilled) {
        for (int64_t y = startY; y <= endY; ++y) {
            for (int sy = 0; sy < SAMPLES; ++sy) {
                const double sampleY =
                    y + (sy + 0.5) / SAMPLES;

                intersections.clear();

                for (int i = 0; i < POINT_COUNT; ++i) {
                    const auto& a = polygon[i];
                    const auto& b = polygon[(i + 1) % POINT_COUNT];

                    if ((a.second <= sampleY && b.second > sampleY) ||
                        (b.second <= sampleY && a.second > sampleY)) {

                        const double t =
                            (sampleY - a.second) /
                            (b.second - a.second);

                        intersections.push_back(
                            a.first + t * (b.first - a.first)
                        );
                    }
                }

                std::sort(intersections.begin(), intersections.end());

                for (int64_t x = startX; x <= endX; ++x) {
                    for (int sx = 0; sx < SAMPLES; ++sx) {
                        const double sampleX =
                            static_cast<double>(x) +
                            (sx + 0.5) / SAMPLES;

                        if (inside(sampleX, intersections)) {
                            const size_t index =
                                static_cast<size_t>(y - startY) * width +
                                static_cast<size_t>(x - startX);

                            ++coverage[index];
                        }
                    }
                }
            }
        }
    } else {
        // Walk only the edges that can reach a scanline, and only the x
        // range those edges can cover. A stamp keeps the "one hit per
        // sample" semantics of the old full-width scan.
        std::vector<std::uint64_t> sampleStamp(width * height, 0);
        std::uint64_t sampleId = 0;

        for (int64_t y = startY; y <= endY; ++y) {
            for (int sy = 0; sy < SAMPLES; ++sy) {
                const double sampleY =
                    static_cast<double>(y) +
                    (sy + 0.5) / SAMPLES;

                ++sampleId;

                for (const int i :
                     outlineEdges[static_cast<std::size_t>(y - startY)]) {
                    const auto& a = polygon[i];
                    const auto& b = polygon[(i + 1) % POINT_COUNT];

                    if (sampleY < std::min(a.second, b.second) - 0.5 ||
                        sampleY > std::max(a.second, b.second) + 0.5)
                        continue;

                    const double dx = b.first - a.first;
                    const double dy = b.second - a.second;
                    const double len2 = dx * dx + dy * dy;

                    const int64_t firstX = std::max<int64_t>(
                        startX,
                        static_cast<int64_t>(
                            std::floor(std::min(a.first, b.first) - 1.0)
                        )
                    );

                    const int64_t lastX = std::min<int64_t>(
                        endX,
                        static_cast<int64_t>(
                            std::ceil(std::max(a.first, b.first) + 1.0)
                        )
                    );

                    for (int64_t x = firstX; x <= lastX; ++x) {
                        for (int sx = 0; sx < SAMPLES; ++sx) {
                            const double sampleX =
                                static_cast<double>(x) +
                                (sx + 0.5) / SAMPLES;

                            double t = 0.0;

                            if (len2 > 0.0) {
                                t = ((sampleX - a.first) * dx +
                                     (sampleY - a.second) * dy) / len2;

                                t = std::clamp(t, 0.0, 1.0);
                            }

                            const double ex = a.first + t * dx;
                            const double ey = a.second + t * dy;

                            const double ddx = sampleX - ex;
                            const double ddy = sampleY - ey;

                            if (ddx * ddx + ddy * ddy <= 0.25) {
                                const size_t index =
                                    static_cast<size_t>(y - startY) * width +
                                    static_cast<size_t>(x - startX);

                                if (sampleStamp[index] != sampleId) {
                                    sampleStamp[index] = sampleId;
                                    ++coverage[index];
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Bounds are already clipped to the raster, so every index below is
    // inside both the coverage buffer and the screen.
    for (int64_t y = startY; y <= endY; ++y) {
        for (int64_t x = startX; x <= endX; ++x) {
            const size_t index =
                static_cast<size_t>(y - startY) * width +
                static_cast<size_t>(x - startX);

            const unsigned int covered = coverage[index];

            if (covered == 0)
                continue;

            uint32_t background = 0;

            if (!screen.getPixel(
                static_cast<unsigned int>(x),
                static_cast<unsigned int>(y),
                background
            ))
                return false;

            const double alpha =
                static_cast<double>(covered) / TOTAL;

            if (!screen.setPixel(
                static_cast<unsigned int>(x),
                static_cast<unsigned int>(y),
                blend(background, shape.style.color, alpha)
            ))
                return false;
        }
    }

    return true;
}


} // namespace Pixel::OBJ