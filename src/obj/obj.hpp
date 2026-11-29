
#pragma once

#include "../../include/help.hpp"
#include "../IO/screen.hpp"
#include "../lifetime.hpp"
#include "../transform.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <climits>
#include <limits>
#include <utility>
#include <vector>

namespace Pixel::OBJ {

// ============================================================
// CONSTANTS
// ============================================================

namespace Internal {

    constexpr double PI =
        3.1415926535897932384626433832795;

    constexpr unsigned int CIRCLE_POINTS = 360;

    constexpr float DEFAULT_INFLUENCE = 30.0f;

    constexpr float EPSILON = 0.0001f;

    inline bool finite(float value) {
        return std::isfinite(value);
    }

    template <typename Target>
    inline bool validScreen(const Target& screen) {
        return screen.initialized;
    }

}

// ============================================================
// OBJECT
// ============================================================

struct Object {

    unsigned int x = 0;
    unsigned int y = 0;

    unsigned int width = 0;
    unsigned int height = 0;

    uint32_t color = Color::RGB_WHITE;
};

// ============================================================
// SHAPE
// ============================================================

struct Shape : public Pixel::LifetimeToken {

    // Standard
    unsigned int x = 0;
    unsigned int y = 0;

    unsigned int width = 0;
    unsigned int height = 0;

    uint32_t color = Color::RGB_WHITE;

    bool isFilled = true;
    bool smooth   = false;

    // Circle
    struct CirclePoint {
        unsigned int id = 0;

        float radius = -1.0f;
        float baseRadius = -1.0f;
        float targetRadius = -1.0f;
        float lastRenderedRadius = -1.0f;

        // 0 = use global circle influence
        unsigned int influence = 0;
    };

    struct Point {
        float x = 0.0f;
        float y = 0.0f;
        float radius = 0.0f;
    };

    std::vector<Point> bodyCorner;
    std::array<CirclePoint, 360> corner{};

    // Default deformation influence
    unsigned int circleInfluence = 30;

    // Additional animatable properties (prepared for rendering)
    Pixel::Rotation rotation;
    Pixel::Scale scale;
    float opacity = 1.0f;

    Pixel::Transform transform() const {
        Pixel::Transform result;

        result.rotation = rotation;
        result.scale = scale;
        result.opacity = opacity;

        if (!bodyCorner.empty()) {
            float sumX = 0.0f;
            float sumY = 0.0f;

            for (const auto& point : bodyCorner) {
                sumX += point.x;
                sumY += point.y;
            }

            result.pivotX = sumX / static_cast<float>(bodyCorner.size());
            result.pivotY = sumY / static_cast<float>(bodyCorner.size());
        } else {
            result.pivotX =
                static_cast<float>(x) + static_cast<float>(width) / 2.0f;
            result.pivotY =
                static_cast<float>(y) + static_cast<float>(height) / 2.0f;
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

        if (!screen.initialized)
            return false;

        for (const auto& rect : objects) {

            if (rect.width == 0 || rect.height == 0)
                continue;

            for (uint64_t y = 0; y < rect.height; ++y) {

                for (uint64_t x = 0; x < rect.width; ++x) {

                    const uint64_t px =
                        static_cast<uint64_t>(rect.x) + x;

                    const uint64_t py =
                        static_cast<uint64_t>(rect.y) + y;

                    if (px > UINT_MAX || py > UINT_MAX)
                        continue;

                    if (!screen.setPixel(
                        static_cast<unsigned int>(px),
                        static_cast<unsigned int>(py),
                        rect.color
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

        if (!screen.initialized || points.size() < 3)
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

    if (!screen.initialized)
        return false;

    if (shape.width == 0 || shape.height == 0)
        return false;

    const uint64_t x1 = shape.x;
    const uint64_t y1 = shape.y;

    const uint64_t x2 = x1 + shape.width - 1;
    const uint64_t y2 = y1 + shape.height - 1;

    if (shape.isFilled) {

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
    return rectangle(screen, shape, shape.color);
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
// INITIALIZE CIRCLE
// ============================================================

inline bool initializeCircle(Shape& shape) {

    if (shape.width == 0 || shape.height == 0)
        return false;

    const float baseRadius =
        static_cast<float>(
            std::min(shape.width, shape.height) - 1
        ) / 2.0f;

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.corner[i];

        point.id = i + 1;

        if (!Internal::finite(point.baseRadius) ||
            point.baseRadius < 0.0f) {

            point.baseRadius = baseRadius;

            // Detect values manually set before first render
            if (Internal::finite(point.radius) &&
                point.radius >= 0.0f &&
                std::abs(point.radius - baseRadius) >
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

        auto& point = shape.corner[i];

        if (!Internal::finite(point.radius) ||
            point.radius < 0.0f)
            continue;

        if (point.lastRenderedRadius < 0.0f) {

            // First render: initial manual values were
            // already captured by initializeCircle().
            continue;
        }

        if (std::abs(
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
        const auto& point = shape.corner[i];

        if (std::abs(point.targetRadius - point.baseRadius) >
            Internal::EPSILON) {
            anyDeformation = true;
            break;
        }
    }

    if (!anyDeformation) {
        for (unsigned int i = 0; i < 360; ++i) {
            auto& point = shape.corner[i];

            point.radius = point.baseRadius;
            point.lastRenderedRadius = point.baseRadius;
        }

        return true;
    }

    // --------------------------------------------------------
    // Calculate deformation
    // --------------------------------------------------------

    std::array<float, 360> result{};

    for (unsigned int i = 0; i < 360; ++i) {

        const auto& point = shape.corner[i];

        float radius = point.baseRadius;

        // Every changed point influences its neighbors
        for (unsigned int j = 0; j < 360; ++j) {

            const auto& source = shape.corner[j];

            const float difference =
                source.targetRadius - source.baseRadius;

            if (std::abs(difference) < Internal::EPSILON)
                continue;

            const unsigned int influence =
                source.influence == 0
                    ? shape.circleInfluence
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

            const float t =
                static_cast<float>(distance) /
                static_cast<float>(influence);

            // Cosine interpolation
            const float strength =
                0.5f * (1.0f + std::cos(
                    static_cast<float>(Internal::PI) * t
                ));

            radius += difference * strength;
        }

        result[i] = std::max(0.0f, radius);
    }

    // --------------------------------------------------------
    // Apply calculated radii
    // --------------------------------------------------------

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.corner[i];

        point.radius = result[i];

        point.lastRenderedRadius = result[i];
    }

    return true;
}

// ============================================================
// RESET CIRCLE
// ============================================================

inline bool resetCircle(Shape& shape) {

    if (shape.width == 0 || shape.height == 0)
        return false;

    const float radius =
        static_cast<float>(
            std::min(shape.width, shape.height) - 1
        ) / 2.0f;

    for (unsigned int i = 0; i < 360; ++i) {

        auto& point = shape.corner[i];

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
    float newRadius,
    unsigned int influence
) {

    if (point < 1 || point > 360)
        return false;

    if (!Internal::finite(newRadius) || newRadius < 0.0f)
        return false;

    if (!initializeCircle(shape))
        return false;

    auto& p = shape.corner[point - 1];

    p.radius = newRadius;
    p.targetRadius = newRadius;
    p.influence = std::min(influence, 180u);

    return true;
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

    if (shape.width == 0 || shape.height == 0)
        return false;

    if (!updateCircleDeformation(shape))
        return false;

    const double centerX =
        static_cast<double>(shape.x) +
        static_cast<double>(shape.width - 1) / 2.0;

    const double centerY =
        static_cast<double>(shape.y) +
        static_cast<double>(shape.height - 1) / 2.0;

    constexpr int POINT_COUNT = 360;

    std::vector<std::pair<double, double>> polygon;
    polygon.reserve(POINT_COUNT);

    std::vector<std::pair<int, int>> integerPoints;
    integerPoints.reserve(POINT_COUNT);

    double minX = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();

    for (int i = 0; i < POINT_COUNT; ++i) {
        const double angle = i * (Internal::PI / 180.0);
        const double radius = shape.corner[i].radius;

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

    if (!shape.smooth) {
        if (shape.isFilled) {
            if (!Help::fillPolygon(
                screen,
                integerPoints,
                shape.color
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
                shape.color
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

    const int startY = static_cast<int>(std::floor(minY - 1));
    const int endY   = static_cast<int>(std::ceil(maxY + 1));

    const int startX = static_cast<int>(std::floor(minX - 1));
    const int endX   = static_cast<int>(std::ceil(maxX + 1));

    std::vector<double> intersections;
    intersections.reserve(POINT_COUNT);

    auto blend = [](uint32_t bg, uint32_t fg, double alpha) {
        const uint32_t r =
            static_cast<uint32_t>(
                ((bg >> 16) & 255) * (1.0 - alpha) +
                ((fg >> 16) & 255) * alpha
            );

        const uint32_t g =
            static_cast<uint32_t>(
                ((bg >> 8) & 255) * (1.0 - alpha) +
                ((fg >> 8) & 255) * alpha
            );

        const uint32_t b =
            static_cast<uint32_t>(
                (bg & 255) * (1.0 - alpha) +
                (fg & 255) * alpha
            );

        return 0xFF000000u | (r << 16) | (g << 8) | b;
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

    if (!shape.isFilled) {
        const int rowCount = endY - startY + 1;

        outlineEdges.resize(static_cast<std::size_t>(rowCount));

        for (int i = 0; i < POINT_COUNT; ++i) {
            const auto& a = polygon[i];
            const auto& b = polygon[(i + 1) % POINT_COUNT];

            const int firstRow = std::max(
                0,
                static_cast<int>(
                    std::floor(std::min(a.second, b.second) - 0.5)
                ) - startY
            );

            const int lastRow = std::min(
                rowCount - 1,
                static_cast<int>(
                    std::ceil(std::max(a.second, b.second) + 0.5)
                ) - startY
            );

            for (int row = firstRow; row <= lastRow; ++row)
                outlineEdges[static_cast<std::size_t>(row)].push_back(i);
        }
    }

    if (shape.isFilled) {
        for (int y = startY; y <= endY; ++y) {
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

                for (int x = startX; x <= endX; ++x) {
                    for (int sx = 0; sx < SAMPLES; ++sx) {
                        const double sampleX =
                            x + (sx + 0.5) / SAMPLES;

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
        std::vector<std::uint32_t> sampleStamp(width * height, 0);
        std::uint32_t sampleId = 0;

        for (int y = startY; y <= endY; ++y) {
            for (int sy = 0; sy < SAMPLES; ++sy) {
                const double sampleY =
                    y + (sy + 0.5) / SAMPLES;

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

                    const int firstX = std::max(
                        startX,
                        static_cast<int>(
                            std::floor(std::min(a.first, b.first) - 1.0)
                        )
                    );

                    const int lastX = std::min(
                        endX,
                        static_cast<int>(
                            std::ceil(std::max(a.first, b.first) + 1.0)
                        )
                    );

                    for (int x = firstX; x <= lastX; ++x) {
                        for (int sx = 0; sx < SAMPLES; ++sx) {
                            const double sampleX =
                                x + (sx + 0.5) / SAMPLES;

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

    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            const size_t index =
                static_cast<size_t>(y - startY) * width +
                static_cast<size_t>(x - startX);

            const unsigned int covered = coverage[index];

            if (covered == 0)
                continue;

            if (x < 0 || y < 0 ||
                x >= static_cast<int>(screen.width) ||
                y >= static_cast<int>(screen.height))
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
                blend(background, shape.color, alpha)
            ))
                return false;
        }
    }

    return true;
}


} // namespace Pixel::OBJ