// Setup 1: SDL window frontend.
//
// Build:  cmake --build build --target PixelWindow
// Run:    ./build/PixelWindow
//
// Requires a desktop session (DISPLAY / WAYLAND_DISPLAY). Shell::sh(window)
// creates the SDL window/renderer if needed and owns the 60 fps event loop.
// It returns when the shell exits (exit / quit / Ctrl-C / window close).

#include <pixel.hpp>

int main() {
    Pixel::UI::Window window(900, 490);
    window.setName("Pixel - Window");

    if (!Pixel::Shell::sh(window))
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
