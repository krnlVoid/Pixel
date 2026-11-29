#pragma once

// include
#include "screen.hpp"
#include "../obj/text.hpp"

namespace Pixel::IO {

    std::vector<OBJ::Object> objects;

    inline void addPixel(unsigned int x, unsigned int y, uint32_t color) {
        objects.push_back({x, y, color});
    }

    inline bool render(_Screen::Screen_& screen) {
        if (!screen.initialized)
            return false;

        for (const auto& rect : objects) {
            for (unsigned int y = 0; y < rect.height; ++y) {
                for (unsigned int x = 0; x < rect.width; ++x) {
                    if (!screen.setPixel(
                        rect.x + x,
                        rect.y + y,
                        rect.color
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
