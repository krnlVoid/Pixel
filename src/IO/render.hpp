#pragma once

// include
#include "screen.hpp"
#include "../obj/text.hpp"

#include <cstdint>

namespace Pixel::IO {

    inline std::vector<OBJ::Object> objects;

    inline void addPixel(unsigned int x, unsigned int y, uint32_t color) {
        objects.push_back({{x, y, 1, 1}, {color}});
    }

    inline bool render(_Screen::Screen_& screen) {
        if (!screen.state.initialized)
            return false;

        for (const auto& rect : objects) {
            // Do the extent checks in 64-bit arithmetic: unsigned wrap in
            // rect.bounds.x + rect.bounds.width could otherwise land inside the screen and
            // paint an unrelated pixel.
            const std::uint64_t endX =
                static_cast<std::uint64_t>(rect.bounds.x) + rect.bounds.width;
            const std::uint64_t endY =
                static_cast<std::uint64_t>(rect.bounds.y) + rect.bounds.height;

            if (rect.bounds.width == 0 || rect.bounds.height == 0)
                continue;

            if (rect.bounds.x >= screen.geometry.width || rect.bounds.y >= screen.geometry.height ||
                endX > screen.geometry.width || endY > screen.geometry.height) {
                return false;
            }

            for (unsigned int y = 0; y < rect.bounds.height; ++y) {
                for (unsigned int x = 0; x < rect.bounds.width; ++x) {
                    if (!screen.setPixel(
                        rect.bounds.x + x,
                        rect.bounds.y + y,
                        rect.appearance.color
                    )) {
                        return false;
                    }
                }
            }
        }

        return true;
    }

    inline void clear() {
        objects.clear();
    }

} // namespace Pixel::IO
