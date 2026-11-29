#pragma once

// include 
#include "obj.hpp"
#include "../transformed.hpp"

namespace Pixel::OBJ {

enum class ShapeType {
    rectangle,
    circle,
    rounded
};

template <typename Target>
inline bool rounded(
    Target& screen,
    Shape& _shape
) {
    if (!screen.initialized)
        return false;

    const size_t count = _shape.bodyCorner.size();

    if (count < 3)
        return false;

    struct Vertex {
        double x;
        double y;
    };

    std::vector<Vertex> polygon;
    polygon.reserve(count * 13);

    auto lerp = [](const Vertex& a, const Vertex& b, double t) {
        return Vertex {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t
        };
    };

    auto distance = [](const Vertex& a, const Vertex& b) {
        return std::hypot(b.x - a.x, b.y - a.y);
    };

    constexpr int CURVE_STEPS = 12;

    // --------------------------------------------------------
    // Generate rounded corners
    // --------------------------------------------------------

    for (size_t i = 0; i < count; ++i) {
        const auto& previous =
            _shape.bodyCorner[(i + count - 1) % count];

        const auto& current =
            _shape.bodyCorner[i];

        const auto& next =
            _shape.bodyCorner[(i + 1) % count];

        Vertex p0 { previous.x, previous.y };
        Vertex p1 { current.x, current.y };
        Vertex p2 { next.x, next.y };

        if (!std::isfinite(p0.x) || !std::isfinite(p0.y) ||
            !std::isfinite(p1.x) || !std::isfinite(p1.y) ||
            !std::isfinite(p2.x) || !std::isfinite(p2.y))
            return false;

        const double len1 = distance(p0, p1);
        const double len2 = distance(p1, p2);

        if (len1 < 0.001 || len2 < 0.001)
            return false;

        const double radius =
            std::max(0.0, static_cast<double>(current.radius));

        const double r = std::min(
            radius,
            std::min(len1, len2) * 0.5
        );

        if (r <= 0.001) {
            polygon.push_back(p1);
            continue;
        }

        const Vertex start =
            lerp(p1, p0, r / len1);

        const Vertex end =
            lerp(p1, p2, r / len2);

        polygon.push_back(start);

        // Quadratic Bezier curve
        for (int step = 1; step <= CURVE_STEPS; ++step) {
            const double t =
                static_cast<double>(step) / CURVE_STEPS;

            const double u = 1.0 - t;

            polygon.push_back({
                u * u * start.x +
                2.0 * u * t * p1.x +
                t * t * end.x,

                u * u * start.y +
                2.0 * u * t * p1.y +
                t * t * end.y
            });
        }
    }

    if (polygon.size() < 3)
        return false;

    // --------------------------------------------------------
    // Calculate bounds
    // --------------------------------------------------------

    double minX = polygon[0].x;
    double maxX = polygon[0].x;
    double minY = polygon[0].y;
    double maxY = polygon[0].y;

    for (const auto& p : polygon) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            p.x < INT_MIN || p.x > INT_MAX ||
            p.y < INT_MIN || p.y > INT_MAX)
            return false;

        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }

    std::vector<std::pair<int, int>> integerPoints;
    integerPoints.reserve(polygon.size());

    for (const auto& p : polygon) {
        integerPoints.emplace_back(
            static_cast<int>(std::round(p.x)),
            static_cast<int>(std::round(p.y))
        );
    }

    // --------------------------------------------------------
    // Normal rendering
    // --------------------------------------------------------

    if (!_shape.smooth) {
        if (_shape.isFilled) {
            if (!Help::fillPolygon(
                screen,
                integerPoints,
                _shape.color
            ))
                return false;
        }

        for (size_t i = 0; i < integerPoints.size(); ++i) {
            const auto& a = integerPoints[i];
            const auto& b =
                integerPoints[(i + 1) % integerPoints.size()];

            if (!line(
                screen,
                a.first, a.second,
                b.first, b.second,
                _shape.color
            ))
                return false;
        }

        return true;
    }

    // --------------------------------------------------------
    // Smooth rendering: 4x4 scanline supersampling
    // --------------------------------------------------------

    constexpr int SAMPLES = 4;
    constexpr int TOTAL = SAMPLES * SAMPLES;

    const int startX = static_cast<int>(std::floor(minX - 1.0));
    const int endX   = static_cast<int>(std::ceil(maxX + 1.0));
    const int startY = static_cast<int>(std::floor(minY - 1.0));
    const int endY   = static_cast<int>(std::ceil(maxY + 1.0));

    const size_t width =
        static_cast<size_t>(endX - startX + 1);

    const size_t height =
        static_cast<size_t>(endY - startY + 1);

    if (width == 0 || height == 0 ||
        width > std::numeric_limits<size_t>::max() / height)
        return false;

    std::vector<unsigned char> coverage(width * height, 0);
    std::vector<double> intersections;
    intersections.reserve(polygon.size());

    // Calculate pixel coverage.
    for (int y = startY; y <= endY; ++y) {
        for (int sy = 0; sy < SAMPLES; ++sy) {
            const double sampleY =
                y + (sy + 0.5) / SAMPLES;

            intersections.clear();

            for (size_t i = 0; i < polygon.size(); ++i) {
                const auto& a = polygon[i];
                const auto& b =
                    polygon[(i + 1) % polygon.size()];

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

            if (_shape.isFilled) {
                for (size_t i = 0; i + 1 < intersections.size(); i += 2) {
                    const double left = intersections[i];
                    const double right = intersections[i + 1];

                    const int firstX = std::max(
                        startX,
                        static_cast<int>(std::floor(left))
                    );

                    const int lastX = std::min(
                        endX,
                        static_cast<int>(std::ceil(right))
                    );

                    for (int x = firstX; x <= lastX; ++x) {
                        for (int sx = 0; sx < SAMPLES; ++sx) {
                            const double sampleX =
                                x + (sx + 0.5) / SAMPLES;

                            if (sampleX >= left && sampleX < right) {
                                const size_t index =
                                    static_cast<size_t>(y - startY) * width +
                                    static_cast<size_t>(x - startX);

                                ++coverage[index];
                            }
                        }
                    }
                }
            } else {
                // Outline: only inspect pixels near each polygon edge.
                for (size_t i = 0; i < polygon.size(); ++i) {
                    const auto& a = polygon[i];
                    const auto& b =
                        polygon[(i + 1) % polygon.size()];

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

                    const int firstX = std::max(
                        startX,
                        static_cast<int>(std::floor(edgeMinX))
                    );

                    const int lastX = std::min(
                        endX,
                        static_cast<int>(std::ceil(edgeMaxX))
                    );

                    for (int x = firstX; x <= lastX; ++x) {
                        for (int sx = 0; sx < SAMPLES; ++sx) {
                            const double sampleX =
                                x + (sx + 0.5) / SAMPLES;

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
                                const size_t index =
                                    static_cast<size_t>(y - startY) * width +
                                    static_cast<size_t>(x - startX);

                                ++coverage[index];
                            }
                        }
                    }
                }
            }
        }
    }

    // --------------------------------------------------------
    // Blend pixels
    // --------------------------------------------------------

    auto blend = [](
        uint32_t background,
        uint32_t foreground,
        double alpha
    ) -> uint32_t {

        const uint32_t r = static_cast<uint32_t>(
            ((background >> 16) & 255) * (1.0 - alpha) +
            ((foreground >> 16) & 255) * alpha
        );

        const uint32_t g = static_cast<uint32_t>(
            ((background >> 8) & 255) * (1.0 - alpha) +
            ((foreground >> 8) & 255) * alpha
        );

        const uint32_t b = static_cast<uint32_t>(
            (background & 255) * (1.0 - alpha) +
            (foreground & 255) * alpha
        );

        return 0xFF000000u | (r << 16) | (g << 8) | b;
    };

    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            if (x < 0 || y < 0 ||
                x >= static_cast<int>(screen.width) ||
                y >= static_cast<int>(screen.height))
                continue;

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
                blend(background, _shape.color, alpha)
            ))
                return false;
        }
    }

    return true;
}

// -------------------------------------------------------------------------
// DRAW
// -------------------------------------------------------------------------

// Type-erased dispatch for the common shape types. When the shape carries a
// transform, all output is routed through a TransformedTarget so rotation,
// scale and opacity actually reach the pixel buffer.
template <typename Target>
inline bool drawImpl(
    Target& screen,
    Shape& shape,
    ShapeType type
) {
    switch (type) {

        case ShapeType::rectangle:
            return rectangle(screen, shape);

        case ShapeType::circle:
            return circle(screen, shape);

        case ShapeType::rounded:
            return rounded(screen, shape);
    }

    return false;
}

template <typename Target>
inline bool draw(
    Target& screen,
    Shape& shape,
    ShapeType type = ShapeType::rectangle
) {
    if (!screen.initialized)
        return false;

    const Pixel::Transform shapeTransform = shape.transform();

    if (shapeTransform.active()) {
        Pixel::TransformedTarget<Target> adapted(screen, shapeTransform);
        return drawImpl(adapted, shape, type);
    }

    return drawImpl(screen, shape, type);
}

} // namespace Pixel::OBJ