#pragma once

// Temporary geometry scaling shared by Frame, Button, Bind and the object
// primitives. The original values are restored after the draw so animations
// keep owning the real bounds. Both the host type and the scale are template
// parameters: this keeps the header usable while Shape/Text are still being
// declared.

#include "../include/Dezimal.hpp"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace Pixel::Detail {

template <typename ShapeType, typename Scale>
struct ShapeGeometryGuard {
    ShapeType& shape;
    bool active = false;

    unsigned int x;
    unsigned int y;
    unsigned int width;
    unsigned int height;
    unsigned int circleWidth;
    unsigned int circleHeight;
    std::vector<typename ShapeType::Point> bodyCorner;
    std::array<typename ShapeType::CirclePoint, 360> corner;

    explicit ShapeGeometryGuard(ShapeType& source, const Scale& scale)
        : shape(source),
          active(scale.active()),
          x(source.bounds.x),
          y(source.bounds.y),
          width(source.bounds.width),
          height(source.bounds.height),
          circleWidth(source.geometry.circleRadiusWidth),
          circleHeight(source.geometry.circleRadiusHeight),
          bodyCorner(source.geometry.bodyCorner),
          corner(source.geometry.corner)
    {
        if (!active)
            return;

        shape.bounds.x = static_cast<unsigned int>(std::max(
            0, scale.positionX(static_cast<int>(x))
        ));
        shape.bounds.y = static_cast<unsigned int>(std::max(
            0, scale.positionY(static_cast<int>(y))
        ));
        shape.bounds.width = scale.dimensionX(width);
        shape.bounds.height = scale.dimensionY(height);

        for (auto& point : shape.geometry.bodyCorner) {
            point.x = scale.decimalX(point.x);
            point.y = scale.decimalY(point.y);
            point.radius = scale.decimalX(point.radius);
        }

        for (auto& point : shape.geometry.corner) {
            point.radius = scale.decimalX(point.radius);
            point.baseRadius = scale.decimalX(point.baseRadius);
            point.targetRadius = scale.decimalX(point.targetRadius);
            point.lastRenderedRadius = scale.decimalX(point.lastRenderedRadius);
        }

        shape.geometry.circleRadiusWidth = shape.bounds.width;
        shape.geometry.circleRadiusHeight = shape.bounds.height;
    }

    ~ShapeGeometryGuard() {
        if (!active)
            return;

        shape.bounds.x = x;
        shape.bounds.y = y;
        shape.bounds.width = width;
        shape.bounds.height = height;
        shape.geometry.circleRadiusWidth = circleWidth;
        shape.geometry.circleRadiusHeight = circleHeight;
        shape.geometry.bodyCorner = std::move(bodyCorner);
        shape.geometry.corner = corner;
    }

    ShapeGeometryGuard(const ShapeGeometryGuard&) = delete;
    ShapeGeometryGuard& operator=(const ShapeGeometryGuard&) = delete;
};

template <typename TextType, typename Scale>
struct TextGeometryGuard {
    TextType& text;
    bool active = false;

    int x;
    int y;
    unsigned int size;

    explicit TextGeometryGuard(TextType& source, const Scale& scale)
        : text(source),
          active(scale.active()),
          x(source.geometry.x),
          y(source.geometry.y),
          size(source.style.size)
    {
        if (!active)
            return;

        text.geometry.x = scale.positionX(x);
        text.geometry.y = scale.positionY(y);
        text.style.size = std::max(1u, scale.dimensionY(size));
    }

    ~TextGeometryGuard() {
        if (!active)
            return;

        text.geometry.x = x;
        text.geometry.y = y;
        text.style.size = size;
    }

    TextGeometryGuard(const TextGeometryGuard&) = delete;
    TextGeometryGuard& operator=(const TextGeometryGuard&) = delete;
};

} // namespace Pixel::Detail
