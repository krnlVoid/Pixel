#include "bench.hpp"

#include "../include/pixel.hpp"

int main() {
    Pixel::UI::Window window(800, 600);
    window.state.initialized = true; // no SDL window/texture needed for CPU path

    // Drop the constructor's initial full-frame upload entry before timing.
    window.render();

    PixelBench::bench("window clear 200x200 dirty", 1000, [&] {
        window.upload.drawn.reset();
        window.upload.drawn.include(300, 200);
        window.upload.drawn.include(499, 399);
        window.render();
        return PixelBench::checksum(window.framebuffer.pixels);
    });

    PixelBench::bench("window clear full 800x600", 500, [&] {
        window.upload.drawn.reset();
        window.upload.drawn.includeAll(800, 600);
        window.render();
        return PixelBench::checksum(window.framebuffer.pixels);
    });

    PixelBench::bench("window move 1px (two rects)", 2000, [&] {
        window.upload.drawn.reset();
        window.upload.newUpload.reset();
        window.upload.drawn.include(10, 10);
        window.upload.newUpload.include(500, 10);
        window.render();
        return PixelBench::checksum(window.framebuffer.pixels);
    });

    return 0;
}
