#pragma once

// include
#include <cmath>
#include <cstdint>

namespace Pixel {

// Shared transform properties for all animatable objects.
struct Rotation {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Scale {
    float x = 1.0f;
    float y = 1.0f;
};

// ------------------------------------------------------------
// TRANSFORM
// ------------------------------------------------------------

// Describes how source pixels are mapped into the target buffer.
// Only rotation.z is used for the 2D mapping; x and y are kept for
// future 3D/perspective work.
struct Transform {

    Rotation rotation;
    Scale scale;

    float opacity = 1.0f;

    // Point around which rotation and scaling are applied.
    float pivotX = 0.0f;
    float pivotY = 0.0f;

    // Color returned to blenders while a transform is active. This avoids
    // blending against the destination twice.
    std::uint32_t background = 0xFF000000u;

    bool active() const {
        return rotation.z != 0.0f ||
               scale.x != 1.0f ||
               scale.y != 1.0f ||
               opacity != 1.0f;
    }

    void apply(float x, float y, float& outX, float& outY) const {
        constexpr float PI = 3.14159265358979323846f;

        const float scaledX = (x - pivotX) * scale.x;
        const float scaledY = (y - pivotY) * scale.y;

        const float angle = rotation.z * PI / 180.0f;
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);

        outX = pivotX + scaledX * cosine - scaledY * sine;
        outY = pivotY + scaledX * sine + scaledY * cosine;
    }
};

} // namespace Pixel
