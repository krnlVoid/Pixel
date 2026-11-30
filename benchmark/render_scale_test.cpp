#include "../include/pixel.hpp"

#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (condition)
        return;

    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}

struct CountingDrawable : Pixel::UI::Drawable {
    int draws = 0;

    void draw(Pixel::UI::Window& window) override {
        ++draws;

        for (unsigned int y = 0; y < 2; ++y) {
            for (unsigned int x = 0; x < 2; ++x)
                window.setPixel(x, y, 0xFF00FF00u);
        }
    }
};

struct ForeverAnimation : Pixel::UI::Animatable {
    void update() override {}
    bool finished() const override { return false; }
};

void testDownsampleHelper() {
    const std::uint32_t source[4] = {
        0xFFFF0000u, 0xFFFF0000u,
        0xFF0000FFu, 0xFF0000FFu
    };

    const std::uint32_t color =
        Pixel::Detail::downsamplePixel(source, 2, 2, 0, 0, 2.0);

    check(((color >> 16) & 0xFFu) > 100, "downsample keeps red");
    check((color & 0xFFu) > 100, "downsample keeps blue");
}

void testWindowScale() {
    Pixel::UI::Window window(40, 20);
    window.state.initialized = true; // CPU-only path

    check(window.setRenderScale(Dezimal("2")),
          "render scale 2 accepted");
    check(window.geometry.width == 80 && window.geometry.height == 40,
          "internal buffer is 2x");
    check(window.outputWidth() == 40 && window.outputHeight() == 20,
          "output size stays at window size");
    check(window.renderScale().toDouble() == 2.0,
          "render scale is exposed as Dezimal");

    check(!window.setRenderScale(Dezimal("9")),
          "scale above 4 rejected");
    check(!window.setRenderScale(Dezimal("0.1")),
          "scale below 0.25 rejected");

    Pixel::OBJ::Shape shape;
    shape.style.color = 0xFFFF0000u;
    shape.style.isFilled = true;

    Pixel::UI::Frame frame(window);
    frame.geometry = {0, 0, 10, 10};
    frame.content.shape = &shape;
    frame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::rectangle;
    frame.update(window);

    window.render();

    std::uint32_t color = 0;
    check(window.getPixel(1, 1, color) && color == 0xFFFF0000u,
          "frame geometry is rasterised at 2x");
    check(window.getPixel(20, 1, color) && color != 0xFFFF0000u,
          "2x geometry stops at the scaled edge");
    check(window.getOutputPixel(5, 5, color) &&
          color == 0xFFFF0000u,
          "output pixel inside the shape is red");
    check(window.getOutputPixel(15, 5, color) &&
          color != 0xFFFF0000u,
          "output pixel outside the shape is background");

    const std::vector<std::uint32_t> output = window.resolveToOutput();
    check(output.size() == 40u * 20u, "resolved frame has output size");
    check(output[5u * 40u + 5u] == 0xFFFF0000u,
          "resolved frame contains the scaled shape");

    window.setSize(30, 15);
    check(window.outputWidth() == 30 && window.outputHeight() == 15,
          "resize keeps output size");
    check(window.geometry.width == 60 && window.geometry.height == 30,
          "resize keeps the internal scale");
}

void testStaticCache() {
    Pixel::UI::Window window(20, 10);
    window.state.initialized = true;

    CountingDrawable drawable;
    window.addObject(&drawable);

    window.render();
    const int afterFirst = drawable.draws;
    check(afterFirst == 1, "first frame is rasterised");

    window.render();
    check(drawable.draws == afterFirst,
          "unchanged static frame is skipped");

    drawable.invalidate();
    window.render();
    check(drawable.draws == afterFirst + 1,
          "drawable revision triggers redraw");

    window.invalidate();
    window.render();
    check(drawable.draws == afterFirst + 2,
          "window invalidation triggers redraw");

    window.addAnimation(std::make_unique<ForeverAnimation>());
    window.update();
    window.render();
    window.update();
    window.render();
    check(drawable.draws > afterFirst + 2,
          "animations keep the frame dirty");
}

} // namespace

int main() {
    testDownsampleHelper();
    testWindowScale();
    testStaticCache();

    Pixel::Screen screen;
    check(screen.setRenderScale(Dezimal("2")),
          "screen render scale accepted before init");
    check(screen.renderScale().toDouble() == 2.0,
          "screen exposes render scale as Dezimal");
    check(!screen.setRenderScale(Dezimal("5")),
          "screen rejects scale above 4");

    if (failures != 0) {
        std::cerr << failures << " render-scale check(s) failed\n";
        return 1;
    }

    std::cout << "render scale test OK\n";
    return 0;
}
