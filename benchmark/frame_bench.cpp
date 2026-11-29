#include "bench.hpp"

#include "../include/pixel.hpp"

int main() {
    Pixel::UI::Window window(800, 600);
    window.initialized = true; // CPU draw path only, no GPU present

    Pixel::OBJ::Text header(
        40,
        40,
        "Hällo Pixel -- UTF-8",
        Pixel::OBJ::FontPreset::Inter
    );
    header.color = 0xFFFFFFFFu;
    header.setSize(18);

    Pixel::UI::Frame headerFrame(window);
    headerFrame.bounds = {40, 40, 200, 60};
    headerFrame.content.text = &header;
    headerFrame.rotation.z = 22.5f;
    headerFrame.scale.x = 1.25f;
    headerFrame.scale.y = 1.25f;
    headerFrame.opacity = 0.85f;

    Pixel::UI::Button button;
    button.bounds = {40, 140, 160, 50};
    button.metadata.name = "Klick";
    button.style.rounded = true;
    button.style.smooth = true;
    button.style.cornerRadius = 16.0f;
    button.text.center = true;
    button.text.text = "Klick";
    button.text.font = Pixel::OBJ::FontPreset::JetBrainsMono;
    button.text.size = 24;
    button.text.color = 0xFFFFFFFFu;
    button.rotation.z = 30.0f;
    button.scale.x = 1.3f;
    button.scale.y = 1.3f;
    button.opacity = 0.8f;
    button.create(window);

    Pixel::OBJ::Shape circle;
    circle.color = 0xFFFFCC00u;
    circle.isFilled = true;
    circle.smooth = true;

    Pixel::UI::Frame circleFrame(window);
    circleFrame.bounds = {40, 240, 100, 100};
    circleFrame.content.shape = &circle;
    circleFrame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::circle;
    circleFrame.rotation.z = 45.0f;
    circleFrame.scale.x = 1.5f;
    circleFrame.scale.y = 1.5f;
    circleFrame.opacity = 0.7f;
    circleFrame.update(window); // copies bounds into the shape

    window.render(); // warm glyph caches, transform pool, branch state

    PixelBench::bench(
        "example-like frame, CPU draw+upload-list",
        120,
        [&] {
            window.render();
            return PixelBench::checksum(window.pixels);
        }
    );

    return 0;
}
