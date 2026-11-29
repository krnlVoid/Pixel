#pragma once

// include
#include <cstdint>

#include "../../include/color.hpp"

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

        float startX = 0;
        float startY = 0;
        float startZ = 0;

        float endX = 0;
        float endY = 0;
        float endZ = 0;
    } rotation;

    struct {
        bool enabled = false;

        float startX = 1;
        float startY = 1;

        float endX = 1;
        float endY = 1;
    } scale;

    struct {
        bool enabled = false;

        float start = 1;
        float end = 1;
    } opacity;

    struct {
        bool enabled = false;

        std::uint32_t start = Color::RGB_WHITE;
        std::uint32_t end = Color::RGB_WHITE;
    } color;

    struct {
        bool enabled = false;

        float start = 0;
        float end = 0;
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

    unsigned int duration = 1000;
    bool loop = false;
};

} // namespace Pixel::UI
