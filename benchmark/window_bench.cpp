#include "bench.hpp"

#include "../include/pixel.hpp"

int main() {
    Pixel::UI::Window window(800, 600);
    window.initialized = true; // no SDL window/texture needed for CPU path

    // Drop the constructor's initial full-frame upload entry before timing.
    window.render();

    PixelBench::bench("window clear 200x200 dirty", 1000, [&] {
        window.drawn_.reset();
        window.drawn_.include(300, 200);
        window.drawn_.include(499, 399);
        window.render();
        return PixelBench::checksum(window.pixels);
    });

    PixelBench::bench("window clear full 800x600", 500, [&] {
        window.drawn_.reset();
        window.drawn_.includeAll(800, 600);
        window.render();
        return PixelBench::checksum(window.pixels);
    });

    PixelBench::bench("window move 1px (two rects)", 2000, [&] {
        window.drawn_.reset();
        window.newUpload_.reset();
        window.drawn_.include(10, 10);
        window.newUpload_.include(500, 10);
        window.render();
        return PixelBench::checksum(window.pixels);
    });

    return 0;
}
