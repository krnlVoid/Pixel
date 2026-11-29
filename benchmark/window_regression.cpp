#include "../include/pixel.hpp"

#include <cstdio>

namespace {

struct Mover : Pixel::UI::Drawable {
    int x = 10;
    std::uint32_t color = 0xFFFF0000u;

    void draw(Pixel::UI::Window& window) override {
        window.setPixel(static_cast<unsigned int>(x), 10, color);
    }
};

int fail(const char* what) {
    std::printf("FAIL: %s\n", what);
    return 1;
}

} // namespace

int main() {
    Pixel::UI::Window window(800, 600);
    window.initialized = true; // CPU buffer only

    Mover mover;
    window.addObject(&mover);

    window.render();

    std::uint32_t pixel = 0;
    window.getPixel(10, 10, pixel);
    if (pixel != 0xFFFF0000u)
        return fail("first frame did not draw the old position");

    mover.x = 500;
    mover.color = 0xFF00FF00u;

    // Emulate the start of the next frame: erase the old position and
    // inspect the upload list before it is consumed by render().
    window.clear();

    if (window.uploads_.size() != 1)
        return fail("expected exactly one erased rectangle");

    const auto oldRect = window.uploads_.front();
    std::printf(
        "old rect: x=%d..%d y=%d..%d\n",
        oldRect.minX,
        oldRect.maxX,
        oldRect.minY,
        oldRect.maxY
    );

    if (oldRect.minX != 10 || oldRect.maxX != 10 ||
        oldRect.minY != 10 || oldRect.maxY != 10)
        return fail("old rectangle is not the 1x1 pixel that moved");

    mover.draw(window);

    std::printf(
        "new rect: x=%d..%d y=%d..%d\n",
        window.newUpload_.minX,
        window.newUpload_.maxX,
        window.newUpload_.minY,
        window.newUpload_.maxY
    );

    if (window.newUpload_.minX != 500 || window.newUpload_.maxX != 500 ||
        window.newUpload_.minY != 10 || window.newUpload_.maxY != 10)
        return fail("new rectangle includes the origin or the area between");

    window.render();

    window.getPixel(10, 10, pixel);
    std::printf("old pixel after move: %08X\n", pixel);
    if (pixel != Color::RGBA_BLACK)
        return fail("old position left a trail");

    window.getPixel(500, 10, pixel);
    std::printf("new pixel after move: %08X\n", pixel);
    if (pixel != 0xFF00FF00u)
        return fail("new position was not drawn");

    std::puts("OK");
    return 0;
}
