#pragma once

// include 
#include "../src/IO/render.hpp"
#include "../src/IO/text.hpp"
#include "../src/IO/control.hpp"
#include "../src/UI/frame.hpp"
#include "../src/UI/animation.hpp"
#include "../src/UI/run.hpp"
#include "../shell/shell.hpp"
#include "../src/structured_api.hpp"

#include <cstdlib> // EXIT_SUCCESS / EXIT_FAILURE come from the standard library

#define PIXEL_VERSION_MAJOR 0
#define PIXEL_VERSION_MINOR 1

namespace Pixel {

// Compatibility aliases. They are kept so old code keeps compiling; prefer
// the canonical paths in new code:
//   Screen     -> Pixel::Screen is fine, or _Screen::Screen_ / _Screen::Screen_::View
//   Shape      -> Pixel::OBJ::Shape (with Shape::Draw / Circle / Polygon groups)
//   Animation  -> Pixel::UI::Animation (with Animation::Factory)
//   ShellView  -> Pixel::Shell::ShellView (with Presentation / Interaction)
//   Polygon    -> correct spelling of the still-supported OBJ::Polygon
using Screen    = _Screen::Screen_;
using Shape     = OBJ::Shape;
using Animation = UI::Animation;
using ShellView = Pixel::Shell::ShellView;
using Polygon   = OBJ::Polygon;

} // namespace Pixel
