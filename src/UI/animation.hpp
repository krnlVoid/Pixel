#pragma once

// include
#include <algorithm>
#include <chrono>
#include <limits>

// Frame, Shape and Animatable must be complete here because update()
// writes to them. window.hpp does not include this header, so no cycle.
#include "frame.hpp"

namespace Pixel::UI {

    struct Animation : Animatable {

        struct State {
            bool enabled = true;
            bool playing = false;
            bool loop = false;
        } state;

        struct Duration {
            unsigned int duration = 1000;
            unsigned int elapsed = 0;
        } duration;

        struct Target {
            UI::Frame* frame = nullptr;
            OBJ::Shape* shape = nullptr;
        } target;

        struct Position {
            int startX = 0;
            int startY = 0;

            int endX = 0;
            int endY = 0;
        } position;

        struct Size {
            unsigned int startWidth = 100;
            unsigned int startHeight = 100;

            unsigned int endWidth = 100;
            unsigned int endHeight = 100;
        } size;

        std::chrono::steady_clock::time_point previousTime;
        std::chrono::steady_clock::time_point pauseUntil{};

        void play() {
            if (state.playing)
                return;

            if (target.frame) {
                position.startX = target.frame->bounds.x;
                position.startY = target.frame->bounds.y;
                size.startWidth = target.frame->bounds.width;
                size.startHeight = target.frame->bounds.height;
            }
            else if (target.shape) {
                position.startX = static_cast<int>(target.shape->x);
                position.startY = static_cast<int>(target.shape->y);
                size.startWidth = target.shape->width;
                size.startHeight = target.shape->height;
            }

            duration.elapsed = 0;
            previousTime = std::chrono::steady_clock::now();
            state.playing = true;
        }

        void stop() {
            state.playing = false;
        }

        void pause(unsigned int milliseconds) {
            state.playing = false;
            pauseUntil = std::chrono::steady_clock::now()
                + std::chrono::milliseconds(milliseconds);
        }

        bool isPaused() const {
            return std::chrono::steady_clock::now() < pauseUntil;
        }

        void update() override {
            if (isPaused()) return;

            if (!state.enabled || !state.playing)
                return;

            auto now = std::chrono::steady_clock::now();

            auto deltaTime =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - previousTime
                ).count();

            previousTime = now;

            if (deltaTime > 0)
                duration.elapsed += static_cast<unsigned int>(deltaTime);

            const double progress = duration.duration > 0
                ? std::clamp(
                    static_cast<double>(duration.elapsed) /
                        static_cast<double>(duration.duration),
                    0.0, 1.0
                )
                : 1.0;

            // Interpolate in double so unsigned values do not wrap around
            // when the end value is smaller than the start value.
            const auto lerpInt = [progress](int start, int end) -> int {
                const double value =
                    static_cast<double>(start) +
                    (static_cast<double>(end) - start) * progress;

                return static_cast<int>(std::clamp(
                    value,
                    static_cast<double>(std::numeric_limits<int>::min()),
                    static_cast<double>(std::numeric_limits<int>::max())
                ));
            };

            const auto lerpUInt = [progress](
                unsigned int start, unsigned int end
            ) -> unsigned int {
                const double value =
                    static_cast<double>(start) +
                    (static_cast<double>(end) - start) * progress;

                return static_cast<unsigned int>(std::clamp(
                    value,
                    0.0,
                    static_cast<double>(
                        std::numeric_limits<unsigned int>::max()
                    )
                ));
            };

            const int x = lerpInt(position.startX, position.endX);
            const int y = lerpInt(position.startY, position.endY);

            const unsigned int width =
                lerpUInt(size.startWidth, size.endWidth);
            const unsigned int height =
                lerpUInt(size.startHeight, size.endHeight);

            if (target.frame) {

                target.frame->bounds.x = x;
                target.frame->bounds.y = y;
                target.frame->bounds.width = width;
                target.frame->bounds.height = height;
            }

            if (target.shape && !target.frame) {

                target.shape->x = static_cast<unsigned int>(
                    std::max(0, x)
                );
                target.shape->y = static_cast<unsigned int>(
                    std::max(0, y)
                );
                target.shape->width = width;
                target.shape->height = height;
            }

            if (progress >= 1.0) {

                if (state.loop) {
                    std::swap(position.startX, position.endX);
                    std::swap(position.startY, position.endY);

                    std::swap(size.startWidth, size.endWidth);
                    std::swap(size.startHeight, size.endHeight);

                    duration.elapsed = 0;
                    previousTime = now;
                } else {
                    state.playing = false;
                }
            }
        }
    };

} // namespace Pixel::UI
