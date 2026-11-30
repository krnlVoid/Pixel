#include "../include/pixel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

namespace {

struct Mover : Pixel::UI::Drawable {
    struct Geometry {
        int x = 10;
    } geometry;

    struct Appearance {
        std::uint32_t color = 0xFFFF0000u;
    } appearance;

    void draw(Pixel::UI::Window& window) override {
        window.setPixel(
            static_cast<unsigned int>(geometry.x), 10, appearance.color
        );
    }
};

struct ResizeObserver : Pixel::UI::Drawable {
    int calls = 0;
    int lastWidth = 0;
    int lastHeight = 0;

    void draw(Pixel::UI::Window&) override {}

    void onWindowResized(Pixel::UI::Window&, int width, int height) override {
        ++calls;
        lastWidth = width;
        lastHeight = height;
    }
};

int fail(const char* what) {
    std::printf("FAIL: %s\n", what);
    return 1;
}

int testSmoothFlagIsAntialiasOnly() {
    Pixel::UI::Window window(100, 100);
    window.state.initialized = true;

    Pixel::UI::Button button;
    button.geometry = {10, 10, 20, 20};
    button.style.smooth = true; // antialiasing must not imply resize scaling
    button.create(window);

    window.render();

    std::uint32_t pixel = 0;
    if (!window.getPixel(10, 10, pixel) || pixel == Color::RGBA_BLACK)
        return fail("button did not draw at its layout position");

    if (!window.setSize(200, 200))
        return fail("button resize setup failed");

    window.render();

    if (!window.getPixel(10, 10, pixel) || pixel == Color::RGBA_BLACK)
        return fail("style.smooth moved the shell-style button");

    if (!window.getPixel(35, 35, pixel) || pixel != Color::RGBA_BLACK)
        return fail("style.smooth unexpectedly scaled the button");

    return 0;
}

int testSmoothResize() {
    Pixel::UI::Window window(100, 100);
    window.state.initialized = true; // CPU buffer only

    Pixel::OBJ::Shape shape;
    shape.bounds.x = 10;
    shape.bounds.y = 10;
    shape.bounds.width = 10;
    shape.bounds.height = 10;
    shape.style.color = 0xFF00FF00u;
    shape.style.smooth = true;          // antialiasing
    shape.style.smoothResize = true;    // separate opt-in for resize scaling

    Pixel::UI::Frame frame(window);
    frame.geometry = {10, 10, 10, 10};
    frame.content.shape = &shape;
    frame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::rectangle;

    window.render();

    std::uint32_t pixel = 0;
    if (!window.getPixel(10, 10, pixel) || pixel != 0xFF00FF00u)
        return fail("smooth shape did not draw at its base position");

    if (!window.setSize(200, 200))
        return fail("smooth resize setup failed");

    const auto scale = window.resizeScale();
    if (std::abs(scale.x - 1.35) > 0.0001 ||
        std::abs(scale.y - 1.35) > 0.0001)
        return fail("resize scale is not damped as documented");

    window.render();

    if (!window.getPixel(14, 14, pixel) || pixel != 0xFF00FF00u)
        return fail("smooth shape did not grow with the window");

    if (!window.getPixel(10, 10, pixel) || pixel != Color::RGBA_BLACK)
        return fail("old shape position was not cleared");

    if (shape.bounds.x != 10 || shape.bounds.y != 10 ||
        shape.bounds.width != 10 || shape.bounds.height != 10)
        return fail("smooth resize mutated the object's base geometry");

    return 0;
}

int testResize() {
    Pixel::UI::Window window(40, 20);
    window.state.initialized = true; // CPU buffer only, no SDL window needed

    ResizeObserver observer;
    window.addObject(&observer);

    if (!window.setPixel(5, 5, 0xFFFF0000u))
        return fail("resize setup could not write a pixel");

    if (!window.setSize(12, 8))
        return fail("setSize failed");

    if (window.geometry.width != 12 || window.geometry.height != 8 ||
        window.framebuffer.pixels.size() != 96u)
        return fail("setSize did not recalibrate the pixel buffer");

    if (observer.calls != 1 || observer.lastWidth != 12 ||
        observer.lastHeight != 8)
        return fail("drawable was not notified about the new size");

    if (!window.upload.needsFullUpload || !window.upload.drawn.empty() ||
        !window.upload.newUpload.empty() || !window.upload.uploads.empty())
        return fail("stale dirty rectangles survived the resize");

    std::uint32_t pixel = 0;
    if (!window.getPixel(5, 5, pixel) || pixel != Color::RGBA_BLACK)
        return fail("resize did not clear the old layout");

    window.setMousePosition(11, 7);
    if (window.input.mouseX != 11 || window.input.mouseY != 7)
        return fail("mouse mapping is wrong after resize");

    // Rapid alternating sizes (as while dragging) must not leak state.
    for (int step = 0; step < 24; ++step) {
        const int width = 8 + (step % 2) * 8;
        const int height = 6 + (step % 2) * 4;
        if (!window.setSize(width, height) || window.geometry.width != width ||
            window.geometry.height != height ||
            window.framebuffer.pixels.size() != static_cast<std::size_t>(width * height))
            return fail("rapid resize changed the wrong dimensions");
    }

    if (observer.calls != 25)
        return fail("drawable missed resize notifications");

    if (window.setSize(0, 10) || window.setSize(10, -1))
        return fail("invalid resize was accepted");

    return 0;
}

int testAttachedLabelFollowsSmoothResize() {
    Pixel::UI::Window window(800, 600);
    window.state.initialized = true; // CPU buffer only

    Pixel::OBJ::Polygon polygon;
    polygon.regular(8, 0.5f, 0.5f, 0.5f, 0.0f);
    polygon.style.color = 0xFF00FFFFu;
    polygon.style.smoothResize = true;
    polygon.bounds.x = 550;
    polygon.bounds.y = 80;
    polygon.bounds.width = 140;
    polygon.bounds.height = 140;

    Pixel::UI::Frame frame(window);
    frame.geometry = {550, 80, 140, 140};
    frame.content.shape = &polygon;
    frame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::polygon;

    Pixel::OBJ::Text label(0, 0, "POLYGON", Pixel::OBJ::FontPreset::Inter);
    label.style.color = 0xFFFFFFFFu;
    label.style.size = 20;

    Pixel::Bind::Placement place;
    place.anchorX = Dezimal("0.5");
    place.anchorY = Dezimal("0.5");
    place.offsetY = -2;
    polygon.attach(label, place);

    struct Box {
        int x0 = std::numeric_limits<int>::max();
        int y0 = std::numeric_limits<int>::max();
        int x1 = -1;
        int y1 = -1;

        bool valid() const { return x0 <= x1 && y0 <= y1; }
        int centerX() const { return (x0 + x1) / 2; }
        int centerY() const { return (y0 + y1) / 2; }
        int width() const { return x1 - x0 + 1; }
    };

    const auto measure = [&]() -> std::pair<Box, Box> {
        window.render();

        Box shape;
        Box text;
        for (int y = 0; y < window.geometry.height; ++y) {
            for (int x = 0; x < window.geometry.width; ++x) {
                const std::uint32_t color =
                    window.framebuffer.pixels[static_cast<std::size_t>(y) *
                                  window.geometry.width + x];
                if (color == 0xFF00FFFFu) {
                    shape.x0 = std::min(shape.x0, x);
                    shape.y0 = std::min(shape.y0, y);
                    shape.x1 = std::max(shape.x1, x);
                    shape.y1 = std::max(shape.y1, y);
                }
                if (color == 0xFFFFFFFFu) {
                    text.x0 = std::min(text.x0, x);
                    text.y0 = std::min(text.y0, y);
                    text.x1 = std::max(text.x1, x);
                    text.y1 = std::max(text.y1, y);
                }
            }
        }
        return {shape, text};
    };

    const auto base = measure();
    if (!base.first.valid() || !base.second.valid())
        return fail("polygon or attached label did not render at base size");

    if (!window.setSize(1200, 900))
        return fail("label resize setup failed");

    const auto grown = measure();
    if (!grown.first.valid() || !grown.second.valid())
        return fail("polygon or attached label disappeared after resize");

    const int dx = grown.second.centerX() - grown.first.centerX();
    const int dy = grown.second.centerY() - grown.first.centerY();
    if (std::abs(dx) > 8 || std::abs(dy) > 8) {
        std::printf(
            "label drift: dx=%d dy=%d shape=%d,%d label=%d,%d\n",
            dx, dy, grown.first.centerX(), grown.first.centerY(),
            grown.second.centerX(), grown.second.centerY()
        );
        return fail("attached label drifted away from the resized polygon");
    }

    if (grown.second.width() <= base.second.width())
        return fail("attached label did not scale with the polygon");

    if (!window.setSize(800, 600))
        return fail("label restore setup failed");

    const auto restored = measure();
    if (!restored.second.valid() ||
        std::abs(restored.second.centerX() - base.second.centerX()) > 2 ||
        std::abs(restored.second.centerY() - base.second.centerY()) > 2)
        return fail("attached label did not return to its base position");

    return 0;
}

} // namespace

int main() {
    Pixel::UI::Window window(800, 600);
    window.state.initialized = true; // CPU buffer only

    Mover mover;
    window.addObject(&mover);

    window.render();

    std::uint32_t pixel = 0;
    window.getPixel(10, 10, pixel);
    if (pixel != 0xFFFF0000u)
        return fail("first frame did not draw the old position");

    mover.geometry.x = 500;
    mover.appearance.color = 0xFF00FF00u;

    // Emulate the start of the next frame: erase the old position and
    // inspect the upload list before it is consumed by render().
    window.clear();

    if (window.upload.uploads.size() != 1)
        return fail("expected exactly one erased rectangle");

    const auto oldRect = window.upload.uploads.front();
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
        window.upload.newUpload.minX,
        window.upload.newUpload.maxX,
        window.upload.newUpload.minY,
        window.upload.newUpload.maxY
    );

    if (window.upload.newUpload.minX != 500 || window.upload.newUpload.maxX != 500 ||
        window.upload.newUpload.minY != 10 || window.upload.newUpload.maxY != 10)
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

    if (testResize() != 0)
        return 1;

    if (testSmoothResize() != 0)
        return 1;

    if (testSmoothFlagIsAntialiasOnly() != 0)
        return 1;

    if (testAttachedLabelFollowsSmoothResize() != 0)
        return 1;

    std::puts("OK");
    return 0;
}
