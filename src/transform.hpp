#pragma once

// include
#include <cmath>
#include <cstdint>

#include "../include/Dezimal.hpp"

namespace Pixel {

// Shared transform properties for all animatable objects.
struct Rotation {
    Dezimal x = 0;
    Dezimal y = 0;
    Dezimal z = 0;
};

struct Scale {
    Dezimal x = 1;
    Dezimal y = 1;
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

    Dezimal opacity = 1;

    // Point around which rotation and scaling are applied.
    Dezimal pivotX = 0;
    Dezimal pivotY = 0;

    // Color returned to blenders while a transform is active. This avoids
    // blending against the destination twice.
    std::uint32_t background = 0xFF000000u;

    bool active() const {
        return rotation.z != 0 ||
               scale.x != 1 ||
               scale.y != 1 ||
               opacity != 1;
    }

    struct TrigValues {
        double sine = 0;
        double cosine = 1;
    };

    // Native trigonometry for render/geometry loops. Dezimal values stay at
    // the API boundary; only the numeric evaluation is done in double.
    TrigValues trig() const {
        const double angle =
            rotation.z.toDouble() * DEG_TO_RAD.toDouble();

        return {std::sin(angle), std::cos(angle)};
    }

    void apply(float x, float y, float& outX, float& outY) const {
        const TrigValues t = trig();
        const double px = pivotX.toDouble();
        const double py = pivotY.toDouble();

        const double scaledX =
            (static_cast<double>(x) - px) * scale.x.toDouble();
        const double scaledY =
            (static_cast<double>(y) - py) * scale.y.toDouble();

        outX = static_cast<float>(
            px + scaledX * t.cosine - scaledY * t.sine
        );
        outY = static_cast<float>(
            py + scaledX * t.sine + scaledY * t.cosine
        );
    }

    // Dezimal overload for geometry callers that already use decimal values.
    void apply(const Dezimal& x, const Dezimal& y,
               Dezimal& outX, Dezimal& outY) const {
        const TrigValues t = trig();
        const double px = pivotX.toDouble();
        const double py = pivotY.toDouble();

        const double scaledX =
            (x.toDouble() - px) * scale.x.toDouble();
        const double scaledY =
            (y.toDouble() - py) * scale.y.toDouble();

        outX = Dezimal(px + scaledX * t.cosine - scaledY * t.sine);
        outY = Dezimal(py + scaledX * t.sine + scaledY * t.cosine);
    }

    // Inverse of apply(): maps a destination point back into source space.
    // Returns false for non-finite input coordinates or a near-zero scale.
    // Other transform fields are not validated here.
    bool applyInverse(float x, float y, float& outX, float& outY) const {
        if (!std::isfinite(x) || !std::isfinite(y))
            return false;

        if (abs(scale.x) < EPSILON ||
            abs(scale.y) < EPSILON)
            return false;

        const TrigValues t = trig();
        const double px = pivotX.toDouble();
        const double py = pivotY.toDouble();

        const double dx = static_cast<double>(x) - px;
        const double dy = static_cast<double>(y) - py;

        const double unrotatedX = dx * t.cosine + dy * t.sine;
        const double unrotatedY = -dx * t.sine + dy * t.cosine;

        const double scaleX = scale.x.toDouble();
        const double scaleY = scale.y.toDouble();

        outX = static_cast<float>(px + unrotatedX / scaleX);
        outY = static_cast<float>(py + unrotatedY / scaleY);
        return true;
    }
};

} // namespace Pixel
