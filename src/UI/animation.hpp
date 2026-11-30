#pragma once

// include
#include <cstdint>

#include "../../include/color.hpp"
#include "../../include/Dezimal.hpp"

namespace Pixel::UI {

// ------------------------------------------------------------
// ANIMATION DESCRIPTION
// ------------------------------------------------------------

// Pure data: which properties should be interpolated, from which
// start value to which end value, and how long it takes.
// The execution engine lives in run.hpp.
struct Animation {

    struct {
        bool enabled = false;

        int startX = 0;
        int startY = 0;
        int endX = 0;
        int endY = 0;
    } position;

    struct {
        bool enabled = false;

        unsigned int startWidth = 0;
        unsigned int startHeight = 0;
        unsigned int endWidth = 0;
        unsigned int endHeight = 0;
    } size;

    struct {
        bool enabled = false;

        Dezimal startX = 0;
        Dezimal startY = 0;
        Dezimal startZ = 0;

        Dezimal endX = 0;
        Dezimal endY = 0;
        Dezimal endZ = 0;
    } rotation;

    struct {
        bool enabled = false;

        Dezimal startX = 1;
        Dezimal startY = 1;

        Dezimal endX = 1;
        Dezimal endY = 1;
    } scale;

    struct {
        bool enabled = false;

        Dezimal start = 1;
        Dezimal end = 1;
    } opacity;

    struct {
        bool enabled = false;

        std::uint32_t start = Color::RGB_WHITE;
        std::uint32_t end = Color::RGB_WHITE;
    } color;

    struct {
        bool enabled = false;

        Dezimal start = 0;
        Dezimal end = 0;
    } cornerRadius;

    struct {
        bool enabled = false;

        unsigned int start = 18;
        unsigned int end = 18;
    } textSize;

    struct {
        bool enabled = false;

        bool start = true;
        bool end = true;
    } visibility;

    struct {
        bool enabled = false;

        bool start = true;
        bool end = true;
    } enabled;

    struct Timing {
        unsigned int duration = 1000;
        bool loop = false;
    } timing;

    // Structured API: common animation descriptions live under
    // Animation::Factory::... .
    struct Factory {
        static Animation blink(
            unsigned int duration,
            std::uint32_t on,
            std::uint32_t off
        ) {
            Animation result;
            result.color = {true, on, off};
            result.timing.duration = duration;
            result.timing.loop = true;
            return result;
        }

        static Animation move(
            int startX, int startY, int endX, int endY,
            unsigned int duration
        ) {
            Animation result;
            result.position = {true, startX, startY, endX, endY};
            result.timing.duration = duration;
            return result;
        }

        static Animation fade(
            Dezimal start, Dezimal end, unsigned int duration
        ) {
            Animation result;
            result.opacity = {true, start, end};
            result.timing.duration = duration;
            return result;
        }
    };
};

} // namespace Pixel::UI
