#pragma once

// include 
#include "obj.hpp"
#include "../transformed.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace Pixel::OBJ {

namespace Internal {

// Guard against absurd vertex counts from regularPolygon()/Polygon builders.
// 100000 vertices is far beyond any practical raster target.
constexpr std::size_t MAX_POLYGON_VERTICES = 100000;

} // namespace Internal

enum class ShapeType {
    rectangle,
    circle,
    rounded,
    polygon
};

template <typename Target>
inline bool rounded(
    Target& screen,
    Shape& _shape
) {
    if (!Internal::validScreen(screen))
        return false;

    const std::size_t count = _shape.geometry.bodyCorner.size();

    if (count < 3)
        return false;

    using Point = std::pair<double, double>;

    std::vector<Internal::RasterPoint> polygon;
    polygon.reserve(count * 13);

    auto lerp = [](
        const Point& a,
        const Point& b,
        double t
    ) {
        return Point {
            a.first + (b.first - a.first) * t,
            a.second + (b.second - a.second) * t
        };
    };

    auto distance = [](const Point& a, const Point& b) {
        return std::hypot(b.first - a.first, b.second - a.second);
    };

    constexpr int CURVE_STEPS = 12;

    // --------------------------------------------------------
    // Generate rounded corners. The public radii stay Dezimal, but the
    // Bezier tessellation only needs float precision and used to dominate
    // the frame benchmark with string-based decimal divisions.
    // --------------------------------------------------------

    for (std::size_t i = 0; i < count; ++i) {
        const auto& previous =
            _shape.geometry.bodyCorner[(i + count - 1) % count];

        const auto& current =
            _shape.geometry.bodyCorner[i];

        const auto& next =
            _shape.geometry.bodyCorner[(i + 1) % count];

        const Point p0 { previous.x.toDouble(), previous.y.toDouble() };
        const Point p1 { current.x.toDouble(), current.y.toDouble() };
        const Point p2 { next.x.toDouble(), next.y.toDouble() };

        if (!std::isfinite(p0.first) || !std::isfinite(p0.second) ||
            !std::isfinite(p1.first) || !std::isfinite(p1.second) ||
            !std::isfinite(p2.first) || !std::isfinite(p2.second))
            return false;

        const double len1 = distance(p0, p1);
        const double len2 = distance(p1, p2);

        if (len1 < 0.001 || len2 < 0.001)
            return false;

        const double radius = std::max(0.0, current.radius.toDouble());
        const double r = std::min(radius, std::min(len1, len2) / 2.0);

        if (r <= 0.001) {
            polygon.push_back({p1.first, p1.second});
            continue;
        }

        const Point start = lerp(p1, p0, r / len1);
        const Point end = lerp(p1, p2, r / len2);

        polygon.push_back({start.first, start.second});

        // Quadratic Bezier curve
        for (int step = 1; step <= CURVE_STEPS; ++step) {
            const double t =
                static_cast<double>(step) / CURVE_STEPS;
            const double u = 1.0 - t;

            const Point point {
                u * u * start.first +
                    2.0 * u * t * p1.first +
                    t * t * end.first,

                u * u * start.second +
                    2.0 * u * t * p1.second +
                    t * t * end.second
            };

            polygon.push_back({point.first, point.second});
        }
    }

    return Internal::rasterizePolygon(screen, polygon, _shape);
}

// -------------------------------------------------------------------------
// POLYGON
// -------------------------------------------------------------------------

// Draw Shape::geometry.polygon. The stored vertices are normalised (0..1) and mapped
// through x/y/width/height, so animating position or size moves the polygon
// with the shape instead of leaving absolute points behind.
template <typename Target>
inline bool polygon(Target& screen, const Shape& shape) {
    if (!Internal::validScreen(screen) || shape.geometry.polygon.size() < 3 ||
        shape.bounds.width == 0 || shape.bounds.height == 0)
        return false;

    const Dezimal originX = shape.bounds.x;
    const Dezimal originY = shape.bounds.y;
    const Dezimal spanX = shape.bounds.width;
    const Dezimal spanY = shape.bounds.height;

    std::vector<Internal::RasterPoint> points;
    points.reserve(shape.geometry.polygon.size());

    for (const auto& vertex : shape.geometry.polygon) {
        if (!Internal::finite(vertex.x) ||
            !Internal::finite(vertex.y))
            continue;

        const Dezimal x = originX + vertex.x * spanX;
        const Dezimal y = originY + vertex.y * spanY;

        points.push_back({x.toDouble(), y.toDouble()});
    }

    if (points.size() < 3)
        return false;

    return Internal::rasterizePolygon(screen, points, shape);
}

// Fill Shape::polygon with the vertices of a regular n-gon. The default
// radius inscribes it in the shape bounds; -90 degrees puts the first
// vertex at the top. Invalid arguments leave the polygon untouched.
inline bool regularPolygon(
    Shape& shape,
    std::size_t sides,
    const Dezimal& radius = Dezimal("0.5"),
    const Dezimal& startAngleDeg = Dezimal(-90)
) {
    if (sides < 3 || sides > Internal::MAX_POLYGON_VERTICES ||
        !Internal::finite(radius) ||
        !Internal::finite(startAngleDeg) || radius <= 0)
        return false;

    std::vector<Shape::Point> vertices;
    vertices.reserve(sides);

    const double step =
        2.0 * Internal::PI.toDouble() / static_cast<double>(sides);
    const double start =
        startAngleDeg.toDouble() * Internal::DEG_TO_RAD.toDouble();
    const double radiusDouble = radius.toDouble();

    for (std::size_t i = 0; i < sides; ++i) {
        const double angle = start + step * static_cast<double>(i);

        const Dezimal px =
            Dezimal("0.5") + std::cos(angle) * radiusDouble;
        const Dezimal py =
            Dezimal("0.5") + std::sin(angle) * radiusDouble;

        if (!Internal::finite(px) || !Internal::finite(py))
            return false;

        vertices.push_back({px, py, 0});
    }

    shape.geometry.polygon = std::move(vertices);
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

        case ShapeType::polygon:
            return polygon(screen, shape);
    }

    return false;
}

template <typename Target, typename Scale = Pixel::Bind::NoScale>
inline bool draw(
    Target& screen,
    Shape& shape,
    ShapeType type = ShapeType::rectangle,
    const Scale& scale = Scale{}
) {
    if (!Internal::validScreen(screen))
        return false;

    // Scaled draws read authored geometry during sync. Nested calls inherit
    // the sync performed by their host entry point.
    if (scale.active() && Pixel::Bind::drawDepth() == 0)
        Pixel::Bind::sync();

    Pixel::Detail::ShapeGeometryGuard guard(shape, scale);

    const Pixel::Transform shapeTransform = shape.transform();

    if (shapeTransform.active()) {
        Pixel::TransformedTarget<Target> adapted(screen, shapeTransform);
        const bool ok = drawImpl(adapted, shape, type);
        // Attached children share the shape's transform because they are
        // drawn into the same adapted target.
        Pixel::Bind::drawChildren(adapted, shape, {}, scale);
        return ok;
    }

    const bool ok = drawImpl(screen, shape, type);
    Pixel::Bind::drawChildren(screen, shape, {}, scale);
    return ok;
}

// -------------------------------------------------------------------------
// POLYGON - a Shape like rectangle, circle and rounded
// -------------------------------------------------------------------------

// Polygon is a Shape whose silhouette comes from Shape::geometry.polygon. It is not a
// separate renderable and needs no Drawable adapter: polygon(), ShapeType and
// UI::Frame accept it exactly like any other Shape. The helpers below only
// build or inspect the inherited normalised vertices.
struct Polygon : Shape {

    // Append a normalised vertex, exactly like a Shape::Point entry. Values
    // outside 0..1 are allowed; the rasteriser clips them to the target.
    bool add(const Dezimal& u, const Dezimal& v) {
        if (!Internal::finite(u) || !Internal::finite(v) ||
            geometry.polygon.size() >= Internal::MAX_POLYGON_VERTICES)
            return false;

        geometry.polygon.push_back({u, v, 0});
        return true;
    }

    // Plain numbers are checked before they are converted to Dezimal, so a
    // NaN/Infinity float is rejected instead of throwing in the constructor.
    template <
        typename U, typename V,
        std::enable_if_t<
            std::is_arithmetic_v<U> && std::is_arithmetic_v<V>,
            int
        > = 0
    >
    bool add(U u, V v) {
        if constexpr (std::is_floating_point_v<U>) {
            if (!std::isfinite(u))
                return false;
        }
        if constexpr (std::is_floating_point_v<V>) {
            if (!std::isfinite(v))
                return false;
        }

        return add(Dezimal(u), Dezimal(v));
    }

    // Replace the vertices with a regular n-gon around (cx, cy). The bounds
    // are derived from the radius, the points are stored normalised in them.
    // -90 degrees puts the first vertex at the top.
    bool regular(
        unsigned sides,
        const Dezimal& cx,
        const Dezimal& cy,
        const Dezimal& radius,
        const Dezimal& startAngleDeg = Dezimal(-90)
    ) {
        if (sides < 3 || sides > Internal::MAX_POLYGON_VERTICES ||
            !Internal::finite(cx) || !Internal::finite(cy) ||
            !Internal::finite(radius) ||
            !Internal::finite(startAngleDeg) || radius <= 0)
            return false;

        return build(sides, cx, cy, radius, startAngleDeg);
    }

    void clear() {
        geometry.polygon.clear();
    }

    bool valid() const {
        if (geometry.polygon.size() < 3 || bounds.width == 0 || bounds.height == 0)
            return false;

        for (const auto& vertex : geometry.polygon) {
            if (!Internal::finite(vertex.x) ||
                !Internal::finite(vertex.y))
                return false;
        }

        return true;
    }

    void extents(Dezimal& minX, Dezimal& minY,
                Dezimal& maxX, Dezimal& maxY) const {
        minX = minY = maxX = maxY = 0;

        const std::vector<DecimalPoint> points =
            absoluteVertices();

        if (points.empty())
            return;

        minX = maxX = points[0].first;
        minY = maxY = points[0].second;

        for (const auto& point : points) {
            minX = min(minX, point.first);
            maxX = max(maxX, point.first);
            minY = min(minY, point.second);
            maxY = max(maxY, point.second);
        }
    }

    // Compatibility overload for callers that still use float outputs.
    void extents(float& minX, float& minY,
                float& maxX, float& maxY) const {
        Dezimal left;
        Dezimal top;
        Dezimal right;
        Dezimal bottom;

        extents(left, top, right, bottom);

        minX = left.toFloat();
        minY = top.toFloat();
        maxX = right.toFloat();
        maxY = bottom.toFloat();
    }

    // Even-odd hit test with the same half-open edge rule the scanline
    // rasteriser uses, so contains() agrees with the filled geometry.polygon.
    bool contains(const Dezimal& x, const Dezimal& y) const {
        if (!valid() ||
            !Internal::finite(x) || !Internal::finite(y))
            return false;

        const std::vector<DecimalPoint> points =
            absoluteVertices();

        bool inside = false;
        const std::size_t count = points.size();

        for (std::size_t i = 0; i < count; ++i) {
            const auto& a = points[i];
            const auto& b = points[(i + 1) % count];

            if ((a.second <= y && b.second > y) ||
                (b.second <= y && a.second > y)) {
                const Dezimal crossing =
                    a.first + (y - a.second) *
                    (b.first - a.first) /
                    (b.second - a.second);

                if (x < crossing)
                    inside = !inside;
            }
        }

        return inside;
    }

    template <
        typename X, typename Y,
        std::enable_if_t<
            std::is_arithmetic_v<X> && std::is_arithmetic_v<Y>,
            int
        > = 0
    >
    bool contains(X x, Y y) const {
        if constexpr (std::is_floating_point_v<X>) {
            if (!std::isfinite(x))
                return false;
        }
        if constexpr (std::is_floating_point_v<Y>) {
            if (!std::isfinite(y))
                return false;
        }

        return contains(Dezimal(x), Dezimal(y));
    }

    // The inherited Shape copy is all a Frame or an animation needs. Kept as
    // a convenience for callers that want an explicit Shape value.
    Shape toShape() const {
        return static_cast<const Shape&>(*this);
    }

    template <typename Target>
    bool draw(Target& target) const {
        Polygon copy = *this;
        return Pixel::OBJ::draw(target, copy, ShapeType::polygon);
    }

    // Attachments are keyed by object identity, so the const draw path has
    // to draw them explicitly (OBJ::draw() sees the temporary copy).
    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawAttached(Target& target, const Scale& scale = Scale{}) const {
        Pixel::Bind::drawChildren(target, *this, {}, scale);
    }

private:
    using DecimalPoint = std::pair<Dezimal, Dezimal>;

    std::vector<DecimalPoint> absoluteVertices() const {
        std::vector<DecimalPoint> points;
        points.reserve(geometry.polygon.size());

        const Dezimal originX = bounds.x;
        const Dezimal originY = bounds.y;
        const Dezimal spanX = bounds.width;
        const Dezimal spanY = bounds.height;

        for (const auto& vertex : geometry.polygon) {
            points.push_back({
                originX + vertex.x * spanX,
                originY + vertex.y * spanY
            });
        }

        return points;
    }

    bool build(unsigned sides, const Dezimal& cx,
               const Dezimal& cy, const Dezimal& radius,
               const Dezimal& startAngleDeg) {
        const Dezimal limit =
            std::numeric_limits<unsigned int>::max();

        const Dezimal left =
            max(Dezimal(0), floor(cx - radius));
        const Dezimal top =
            max(Dezimal(0), floor(cy - radius));
        const Dezimal right =
            min(limit, ceil(cx + radius));
        const Dezimal bottom =
            min(limit, ceil(cy + radius));
        const Dezimal spanX = right - left;
        const Dezimal spanY = bottom - top;

        if (spanX <= 0 || spanY <= 0)
            return false;

        std::vector<Point> result;
        result.reserve(sides);

        const double step =
            2.0 * Internal::PI.toDouble() / static_cast<double>(sides);
        const double start =
            startAngleDeg.toDouble() * Internal::DEG_TO_RAD.toDouble();
        const double radiusDouble = radius.toDouble();
        const double cxDouble = cx.toDouble();
        const double cyDouble = cy.toDouble();

        for (unsigned i = 0; i < sides; ++i) {
            const double angle = start + step * static_cast<double>(i);
            const Dezimal px = cxDouble + std::cos(angle) * radiusDouble;
            const Dezimal py = cyDouble + std::sin(angle) * radiusDouble;

            if (!Internal::finite(px) || !Internal::finite(py))
                return false;

            result.push_back({
                (px - left) / spanX,
                (py - top) / spanY,
                0
            });
        }

        bounds.x = left.toUnsigned();
        bounds.y = top.toUnsigned();
        bounds.width = spanX.toUnsigned();
        bounds.height = spanY.toUnsigned();
        geometry.polygon = std::move(result);

        return true;
    }
};

// Convenience overload: same path as OBJ::draw(shape, ShapeType::polygon).
template <typename Target>
inline bool draw(Target& screen, const Polygon& poly) {
    Polygon copy = poly;
    return Pixel::OBJ::draw(screen, copy, ShapeType::polygon);
}

} // namespace Pixel::OBJ
