#pragma once

// include 
#include "../src/IO/render.hpp"
#include "../src/IO/text.hpp"
#include "../src/UI/frame.hpp"
#include "../src/UI/animation.hpp"
#include "../src/UI/run.hpp"
#include "../shell/shell.hpp"

#define PIXEL_VERSION_MAJOR 0
#define PIXEL_VERSION_MINOR 1
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

namespace Pixel {

using Screen = _Screen::Screen_;
using Shape  = OBJ::Shape;

} // namespace Pixel
