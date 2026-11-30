#pragma once

// include
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>

#include "animation.hpp"
#include "frame.hpp"
#include "window.hpp"
#include "../lifetime.hpp"

namespace Pixel::UI {

// ============================================================
// ANIMATION INTERNAL - INTERPOLATION AND CONVERSION
// ============================================================

namespace AnimationInternal {

    inline double finiteOr(double value, double fallback) {
        return std::isfinite(value) ? value : fallback;
    }

    // Generic numeric interpolation for colour channels and integer bounds.
    inline double interpolate(double start, double end, double t) {
        return start + (end - start) * finiteOr(t, 0.0);
    }

    // Decimal interpolation for every float-based animatable property.
    inline Dezimal interpolateDecimal(
        const Dezimal& start, const Dezimal& end, double t
    ) {
        return start + (end - start) * Dezimal(finiteOr(t, 0.0));
    }

    inline int interpolateToInt(int start, int end, double t) {
        const double value = interpolate(start, end, t);

        return static_cast<int>(std::clamp(
            finiteOr(value, 0.0),
            static_cast<double>(std::numeric_limits<int>::min()),
            static_cast<double>(std::numeric_limits<int>::max())
        ));
    }

    inline unsigned int interpolateToUnsigned(
        unsigned int start, unsigned int end, double t
    ) {
        const double value = interpolate(start, end, t);

        return static_cast<unsigned int>(std::clamp(
            std::round(finiteOr(value, 0.0)),
            0.0,
            static_cast<double>(std::numeric_limits<unsigned int>::max())
        ));
    }

    inline float interpolateToFloat(
        const Dezimal& start, const Dezimal& end, double t
    ) {
        const Dezimal value = interpolateDecimal(start, end, t);

        return clamp(
            value,
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::max()
        ).toFloat();
    }

    inline Dezimal toOpacity(const Dezimal& value) {
        return clamp(value, 0, 1);
    }

    inline std::uint32_t interpolateColor(
        std::uint32_t start, std::uint32_t end, double t
    ) {
        const double progress = std::clamp(finiteOr(t, 0.0), 0.0, 1.0);

        std::uint32_t result = 0;

        for (int shift : {0, 8, 16, 24}) {
            const double a =
                static_cast<double>((start >> shift) & 255u);
            const double b =
                static_cast<double>((end >> shift) & 255u);

            const auto channel = static_cast<std::uint32_t>(std::clamp(
                std::round(interpolate(a, b, progress)),
                0.0, 255.0
            ));

            result |= channel << shift;
        }

        return result;
    }

} // namespace AnimationInternal

// ============================================================
// TYPE CHECK
// ============================================================

template <typename T>
struct IsAnimationTarget
    : std::bool_constant<
          std::is_same_v<T, Frame> ||
          std::is_same_v<T, Button> ||
          std::is_base_of_v<OBJ::Shape, T>
      > {};

// Const targets cannot be written to; do not strip cv-qualifiers here so
// misuse is diagnosed at the public static_assert (U17).
template <typename T>
inline constexpr bool IsAnimationTargetV =
    !std::is_const_v<T> && IsAnimationTarget<T>::value;

// ============================================================
// ANIMATION EXECUTION
// ============================================================

template <typename T>
class AnimationExecution : public Animatable {

    static_assert(
        !std::is_const_v<T>,
        "Pixel::UI::Run cannot animate a const object"
    );

    static_assert(
        IsAnimationTargetV<T>,
        "Pixel::UI::Run supports only Frame, Button, OBJ::Shape "
        "and Shape-derived types such as OBJ::Polygon"
    );

public:

    AnimationExecution(T& object, const Animation& animation)
        : object_(&object),
          animation_(animation),
          lifetime_(object.lifetime()),
          startTime_(Clock::now()) {

        apply(0.0);

        if (animation_.timing.duration == 0) {
            apply(1.0);
            finished_ = true;
        }
    }

    void update() override {

        if (finished_)
            return;

        // The animated object may already be gone. Never touch it again.
        if (lifetime_.expired()) {
            object_ = nullptr;
            finished_ = true;
            return;
        }

        const auto now = Clock::now();

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - startTime_
            ).count();

        const double t = animation_.timing.duration == 0
            ? 1.0
            : std::clamp(
                static_cast<double>(elapsed) /
                    static_cast<double>(animation_.timing.duration),
                0.0, 1.0
            );

        apply(t);

        if (t >= 1.0) {
            if (animation_.timing.loop) {
                // Carry the overshoot into the next cycle instead of
                // restarting at "now" (U18). Long stalls can skip cycles.
                const auto step =
                    std::chrono::milliseconds(animation_.timing.duration);

                while (step.count() > 0 && now - startTime_ >= step)
                    startTime_ += step;
            } else {
                finished_ = true;
            }
        }
    }

    bool finished() const override {
        return finished_;
    }

private:

    using Clock = std::chrono::steady_clock;

    void apply(double t) {

        using namespace AnimationInternal;

        const auto booleanValue = [t](bool start, bool end) {
            return t >= 1.0 ? end : start;
        };

        const auto transform = [&](auto& target) {
            if (animation_.rotation.enabled) {
                target.motion.rotation.x = interpolateToFloat(
                    animation_.rotation.startX,
                    animation_.rotation.endX,
                    t
                );
                target.motion.rotation.y = interpolateToFloat(
                    animation_.rotation.startY,
                    animation_.rotation.endY,
                    t
                );
                target.motion.rotation.z = interpolateToFloat(
                    animation_.rotation.startZ,
                    animation_.rotation.endZ,
                    t
                );
            }

            if (animation_.scale.enabled) {
                target.motion.scale.x = interpolateToFloat(
                    animation_.scale.startX,
                    animation_.scale.endX,
                    t
                );
                target.motion.scale.y = interpolateToFloat(
                    animation_.scale.startY,
                    animation_.scale.endY,
                    t
                );
            }

            if (animation_.opacity.enabled) {
                target.motion.opacity = toOpacity(interpolate(
                    animation_.opacity.start,
                    animation_.opacity.end,
                    t
                ));
            }
        };

        // ----------------------------------------------------
        // FRAME
        // ----------------------------------------------------

        if constexpr (std::is_same_v<T, Frame>) {

            if (animation_.position.enabled) {
                object_->geometry.x = interpolateToInt(
                    animation_.position.startX,
                    animation_.position.endX,
                    t
                );
                object_->geometry.y = interpolateToInt(
                    animation_.position.startY,
                    animation_.position.endY,
                    t
                );
            }

            if (animation_.size.enabled) {
                object_->geometry.width = interpolateToUnsigned(
                    animation_.size.startWidth,
                    animation_.size.endWidth,
                    t
                );
                object_->geometry.height = interpolateToUnsigned(
                    animation_.size.startHeight,
                    animation_.size.endHeight,
                    t
                );
            }

            if (animation_.visibility.enabled) {
                object_->state.visible = booleanValue(
                    animation_.visibility.start,
                    animation_.visibility.end
                );
            }

            if (animation_.enabled.enabled) {
                object_->state.enabled = booleanValue(
                    animation_.enabled.start,
                    animation_.enabled.end
                );
            }

            transform(*object_);

            if (animation_.color.enabled) {
                const std::uint32_t color = interpolateColor(
                    animation_.color.start,
                    animation_.color.end,
                    t
                );

                if (object_->content.shape)
                    object_->content.shape->style.color = color;

                if (object_->content.button)
                    object_->content.button->style.color = color;

                if (object_->content.text)
                    object_->content.text->style.color = color;
            }

            if (animation_.cornerRadius.enabled) {
                const float radius = interpolateToFloat(
                    animation_.cornerRadius.start,
                    animation_.cornerRadius.end,
                    t
                );

                object_->style.cornerRadius = radius;

                if (object_->content.button)
                    object_->content.button->style.cornerRadius = radius;

                if (object_->content.shape) {
                    for (auto& point : object_->content.shape->geometry.bodyCorner)
                        point.radius = radius;
                }
            }

            // OBJ::Text is complete here (frame.hpp includes text.hpp).
            if (animation_.textSize.enabled && object_->content.text) {
                object_->content.text->style.size = interpolateToUnsigned(
                    animation_.textSize.start,
                    animation_.textSize.end,
                    t
                );
            }

            if (object_->content.shape)
                transform(*object_->content.shape);

            if (object_->content.button)
                transform(*object_->content.button);
        }

        // ----------------------------------------------------
        // BUTTON
        // ----------------------------------------------------

        else if constexpr (std::is_same_v<T, Button>) {

            if (animation_.position.enabled) {
                object_->geometry.x = interpolateToInt(
                    animation_.position.startX,
                    animation_.position.endX,
                    t
                );
                object_->geometry.y = interpolateToInt(
                    animation_.position.startY,
                    animation_.position.endY,
                    t
                );
            }

            if (animation_.size.enabled) {
                object_->geometry.width = interpolateToUnsigned(
                    animation_.size.startWidth,
                    animation_.size.endWidth,
                    t
                );
                object_->geometry.height = interpolateToUnsigned(
                    animation_.size.startHeight,
                    animation_.size.endHeight,
                    t
                );
            }

            if (animation_.visibility.enabled) {
                object_->state.visible = booleanValue(
                    animation_.visibility.start,
                    animation_.visibility.end
                );
            }

            if (animation_.enabled.enabled) {
                object_->state.enabled = booleanValue(
                    animation_.enabled.start,
                    animation_.enabled.end
                );
            }

            transform(*object_);

            if (animation_.color.enabled) {
                object_->style.color = interpolateColor(
                    animation_.color.start,
                    animation_.color.end,
                    t
                );
            }

            if (animation_.cornerRadius.enabled) {
                object_->style.cornerRadius = interpolateToFloat(
                    animation_.cornerRadius.start,
                    animation_.cornerRadius.end,
                    t
                );
            }

            if (animation_.textSize.enabled) {
                object_->text.size = interpolateToUnsigned(
                    animation_.textSize.start,
                    animation_.textSize.end,
                    t
                );
            }
        }

        // ----------------------------------------------------
        // SHAPE
        // ----------------------------------------------------

        else if constexpr (std::is_base_of_v<OBJ::Shape, T>) {

            if (animation_.position.enabled) {
                object_->bounds.x = interpolateToUnsigned(
                    static_cast<unsigned int>(
                        std::max(0, animation_.position.startX)
                    ),
                    static_cast<unsigned int>(
                        std::max(0, animation_.position.endX)
                    ),
                    t
                );
                object_->bounds.y = interpolateToUnsigned(
                    static_cast<unsigned int>(
                        std::max(0, animation_.position.startY)
                    ),
                    static_cast<unsigned int>(
                        std::max(0, animation_.position.endY)
                    ),
                    t
                );
            }

            if (animation_.size.enabled) {
                object_->bounds.width = interpolateToUnsigned(
                    animation_.size.startWidth,
                    animation_.size.endWidth,
                    t
                );
                object_->bounds.height = interpolateToUnsigned(
                    animation_.size.startHeight,
                    animation_.size.endHeight,
                    t
                );
            }

            transform(*object_);

            if (animation_.color.enabled) {
                object_->style.color = interpolateColor(
                    animation_.color.start,
                    animation_.color.end,
                    t
                );
            }

            if (animation_.cornerRadius.enabled) {
                const float radius = interpolateToFloat(
                    animation_.cornerRadius.start,
                    animation_.cornerRadius.end,
                    t
                );

                for (auto& point : object_->geometry.bodyCorner)
                    point.radius = radius;
            }
        }
    }

    T* object_;
    Animation animation_;
    std::weak_ptr<const char> lifetime_;

    Clock::time_point startTime_;
    bool finished_ = false;
};

// ============================================================
// RUN TARGET
// ============================================================

template <typename T>
struct RunTarget {

    static_assert(
        !std::is_const_v<T>,
        "Pixel::UI::Run cannot animate a const object"
    );

    static_assert(
        IsAnimationTargetV<T>,
        "Pixel::UI::Run supports only Frame, Button, OBJ::Shape "
        "and Shape-derived types such as OBJ::Polygon"
    );

    struct Binding {
        Window& window;
        T& object;
    } binding;

    RunTarget<T>& operator<<(const Animation& animation) {

        auto execution =
            std::make_unique<AnimationExecution<T>>(binding.object, animation);

        binding.window.addAnimation(std::move(execution));

        return *this;
    }
};

// ============================================================
// RUN
// ============================================================

struct Run {

    struct Binding {
        Window& window;
    } binding;

    explicit Run(Window& window)
        : binding{window} {}

    template <typename T>
    RunTarget<T> operator<<(T& object) {
        static_assert(
            !std::is_const_v<T>,
            "Pixel::UI::Run cannot animate a const object"
        );
        static_assert(
            IsAnimationTargetV<T>,
            "Pixel::UI::Run supports only Frame, Button, OBJ::Shape "
        "and Shape-derived types such as OBJ::Polygon"
        );

        return {{binding.window, object}};
    }
};

} // namespace Pixel::UI
