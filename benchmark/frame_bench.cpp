#include "bench.hpp"

#include "../include/pixel.hpp"

int main() {
    Pixel::UI::Window window(800, 600);
    window.state.initialized = true; // CPU draw path only, no GPU present

    Pixel::OBJ::Text header(
        40,
        40,
        "Hello Pixel -- UTF-8",
        Pixel::OBJ::FontPreset::Inter
    );
    header.style.color = 0xFFFFFFFFu;
    header.setSize(18);

    Pixel::UI::Frame headerFrame(window);
    headerFrame.geometry = {40, 40, 200, 60};
    headerFrame.content.text = &header;
    headerFrame.motion.rotation.z = 22.5f;
    headerFrame.motion.scale.x = 1.25f;
    headerFrame.motion.scale.y = 1.25f;
    headerFrame.motion.opacity = 0.85f;

    Pixel::UI::Button button;
    button.geometry = {40, 140, 160, 50};
    button.metadata.name = "Klick";
    button.style.rounded = true;
    button.style.smooth = true;
    button.style.cornerRadius = 16.0f;
    button.text.center = true;
    button.text.text = "Klick";
    button.text.font = Pixel::OBJ::FontPreset::JetBrainsMono;
    button.text.size = 24;
    button.text.color = 0xFFFFFFFFu;
    button.motion.rotation.z = 30.0f;
    button.motion.scale.x = 1.3f;
    button.motion.scale.y = 1.3f;
    button.motion.opacity = 0.8f;
    button.create(window);

    Pixel::OBJ::Shape circle;
    circle.style.color = 0xFFFFCC00u;
    circle.style.isFilled = true;
    circle.style.smooth = true;

    Pixel::UI::Frame circleFrame(window);
    circleFrame.geometry = {40, 240, 100, 100};
    circleFrame.content.shape = &circle;
    circleFrame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::circle;
    circleFrame.motion.rotation.z = 45.0f;
    circleFrame.motion.scale.x = 1.5f;
    circleFrame.motion.scale.y = 1.5f;
    circleFrame.motion.opacity = 0.7f;
    circleFrame.update(window); // copies bounds into the shape

    window.render(); // warm glyph caches, transform pool, branch state

    PixelBench::bench(
        "example-like frame, CPU draw+upload-list",
        120,
        [&] {
            window.render();
            return PixelBench::checksum(window.framebuffer.pixels);
        }
    );

    PixelBench::bench(
        "example-like frame, animated redraw",
        120,
        [&] {
            // Same scene, but an animation/invalidation forces a real draw.
            circleFrame.invalidate();
            window.render();
            return PixelBench::checksum(window.framebuffer.pixels);
        }
    );

    return 0;
}
