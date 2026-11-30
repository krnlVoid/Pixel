// include
#include "../include/pixel.hpp"
#include "../include/color.hpp"

#include <chrono>
#include <thread>

// The shell is header-only: call Pixel::Shell::sh() / _sh() from any main.cpp.

int main() {
    Pixel::Shell::_sh(Pixel::Shell::ShellMode::STREAMS);

    return 0;

    Pixel::UI::Window window(800, 600);

    if (!window.init())
        return EXIT_FAILURE;

    if (!window.create())
        return EXIT_FAILURE;

    window.setName("Pixel Animation");

    // Font presets: Inter (default), JetBrainsMono, Sans, Mono, Serif.
    // Bundled in fonts/; DejaVu Sans is used automatically if one is missing.
    Pixel::OBJ::Text::setDefaultFont(Pixel::OBJ::FontPreset::Inter);

    // --------------------------------------------------------
    // POLYGON - the same Shape/Frame/Animation path as all others
    // --------------------------------------------------------

    // Small yellow star: the shape is built directly from polygon points.
    Pixel::OBJ::Polygon star;
    star.style.color = Color::RGBA_YELLOW;
    star.style.isFilled = true;
    star.style.smooth = true;
    star.style.smoothResize = true;
    star.bounds.x = 102;
    star.bounds.y = 112;
    star.bounds.width = 76;
    star.bounds.height = 76;

    for (int i = 0; i < 5; ++i) {
        const Dezimal outerAngle =
            Dezimal(-90 + i * 72) * DEG_TO_RAD;
        const Dezimal innerAngle =
            outerAngle + Dezimal(36) * DEG_TO_RAD;

        star.add(
            Dezimal("0.5") + cos(outerAngle) * Dezimal("0.5"),
            Dezimal("0.5") + sin(outerAngle) * Dezimal("0.5")
        );
        star.add(
            Dezimal("0.5") + cos(innerAngle) * Dezimal("0.2"),
            Dezimal("0.5") + sin(innerAngle) * Dezimal("0.2")
        );
    }

    Pixel::UI::Frame starFrame(window);
    starFrame.geometry = {102, 112, 76, 76};
    starFrame.content.shape = &star;
    starFrame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::polygon;

    Pixel::UI::Animation starAnim;
    starAnim.rotation = {true, 0, 0, 0, 0, 0, -360};
    starAnim.timing.duration = 5000;
    starAnim.timing.loop = true;

    Pixel::OBJ::Polygon polygon;
    polygon.style.color = Color::RGBA_CYAN;
    polygon.style.isFilled = true;
    polygon.style.smooth = true;
    polygon.style.smoothResize = true;
    polygon.regular(8, 620.0f, 150.0f, 70.0f, -112.5f); // Stoppschild-Oktagon

    Pixel::UI::Frame polygonFrame(window);
    polygonFrame.geometry = {550, 80, 140, 140};
    polygonFrame.content.shape = &polygon;
    polygonFrame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::polygon;

    Pixel::UI::Animation polygonAnim;
    polygonAnim.position = {true, 550, 80, 620, 300};
    polygonAnim.size = {true, 140, 140, 180, 180};
    polygonAnim.color = {true, Color::RGBA_CYAN, Color::RGBA_BLUE};
    polygonAnim.rotation = {true, 0, 0, 0, 0, 0, 360};
    polygonAnim.scale = {true, 1, 1, 1.5f, 1.5f};
    polygonAnim.opacity = {true, 1.0f, 0.3f};
    polygonAnim.timing.duration = 4000;
    polygonAnim.timing.loop = true;

    Pixel::OBJ::Text polygonLabel(
        0, 0, "POLYGON", Pixel::OBJ::FontPreset::Inter
    );
    polygonLabel.style.color = Color::RGBA_WHITE;
    polygonLabel.style.size = 20;

    // Attached to the animated shape itself. Moving, resizing, rotating or
    // scaling the host now carries the label with it; no second frame needed.
    Pixel::Bind::Placement polygonLabelPlace;
    polygonLabelPlace.anchorX = Dezimal("0.5");
    polygonLabelPlace.anchorY = Dezimal("0.5");
    polygonLabelPlace.offsetY = -2;
    polygonLabelPlace.zOrder = 3;
    if (!polygon.attach(polygonLabel, polygonLabelPlace))
        return EXIT_FAILURE;

    Pixel::UI::Run run(window);

    run << star << starAnim;
    run << polygon << polygonAnim;

    // --------------------------------------------------------
    // FRAME + TEXT
    // --------------------------------------------------------

    Pixel::OBJ::Text text(
        0, 0, "Hello Pixel — UTF-8", Pixel::OBJ::FontPreset::Inter
    );
    text.style.color = Color::RGBA_WHITE;

    Pixel::UI::Frame frame(window);
    frame.geometry = {40, 40, 200, 60};
    frame.content.text = &text;

    Pixel::UI::Animation frameAnim;
    frameAnim.position = {true, 40, 40, 400, 300};
    frameAnim.size = {true, 200, 60, 300, 100};
    frameAnim.color = {true, Color::RGBA_RED, Color::RGBA_BLUE};
    frameAnim.textSize = {true, 18, 48};
    frameAnim.visibility = {true, true, true};
    frameAnim.enabled = {true, true, true};
    frameAnim.rotation = {true, 0, 0, 0, 0, 0, 360};
    frameAnim.scale = {true, 1, 1, 1.5f, 1.5f};
    frameAnim.opacity = {true, 0.0f, 1.0f};
    frameAnim.timing.duration = 5000;
    frameAnim.timing.loop = true;

    run << frame << frameAnim;

    // --------------------------------------------------------
    // BUTTON
    // --------------------------------------------------------

    Pixel::UI::Button button;
    button.metadata.name = "Klick";
    button.style.rounded = true;
    button.style.smooth  = true;
    button.config.smoothResize  = true;
    button.text.center = true;
    button.text.font = Pixel::OBJ::FontPreset::JetBrainsMono;
    button.geometry = {40, 140, 160, 50};
    button.create(window);
    button.action.onClick = []() {
        std::cout << "Button clicked!\n";
    };

    Pixel::UI::Animation buttonAnim;
    buttonAnim.position = {true, 40, 140, 500, 400};
    buttonAnim.size = {true, 160, 50, 240, 80};
    buttonAnim.color = {true, Color::RGBA_GREEN, Color::RGBA_DARKGREEN};
    buttonAnim.cornerRadius = {true, 4.0f, 24.0f};
    buttonAnim.visibility = {true, true, true};
    buttonAnim.enabled = {true, true, true};
    buttonAnim.textSize = {true, 18, 32};
    buttonAnim.rotation = {true, 0, 0, 0, 0, 0, 90};
    buttonAnim.scale = {true, 1, 1, 2.0f, 2.0f};
    buttonAnim.opacity = {true, 0.3f, 1.0f};
    buttonAnim.timing.duration = 6000;
    buttonAnim.timing.loop = true;

    run << button << buttonAnim;

    // --------------------------------------------------------
    // SHAPE 
    // --------------------------------------------------------

    Pixel::OBJ::Shape shape;
    shape.style.color = Color::RGBA_YELLOW;
    shape.style.isFilled = true;
    shape.style.smooth = true;
    shape.style.smoothResize = true;

    Pixel::UI::Frame shapeFrame(window);
    shapeFrame.geometry = {40, 240, 100, 100};
    shapeFrame.content.shape = &shape;

    Pixel::UI::Animation shapeAnim;
    shapeAnim.position = {true, 40, 240, 600, 500};
    shapeAnim.size = {true, 100, 100, 180, 180};
    shapeAnim.color = {true, Color::RGBA_YELLOW2, Color::RGBA_WHITE};
    shapeAnim.cornerRadius = {true, 0.0f, 20.0f};
    shapeAnim.rotation = {true, 0, 0, 0, 0, 0, 180};
    shapeAnim.scale = {true, 1, 1, 2.0f, 2.0f};
    shapeAnim.opacity = {true, 1.0f, 0.2f};
    shapeAnim.timing.duration = 3000;
    shapeAnim.timing.loop = true;

    run << shape << shapeAnim;

    // --------------------------------------------------------
    // CLICKABLE TEXT (Frame + fully transparent Button)
    // --------------------------------------------------------

    Pixel::OBJ::Text clickText(
        648, 556, "GOOD DAY", Pixel::OBJ::FontPreset::Inter
    );
    clickText.style.color = Color::RGBA_WHITE;
    clickText.style.size = 18;

    Pixel::UI::Frame clickFrame(window);
    clickFrame.geometry = {640, 550, 140, 32};
    clickFrame.content.text = &clickText;

    Pixel::UI::Button clickArea;
    clickFrame.content.button = &clickArea;
    clickArea.metadata.name.clear();
    clickArea.text.text.clear();
    clickArea.text.size = 0;
    clickArea.geometry.x = clickFrame.geometry.x;
    clickArea.geometry.y = clickFrame.geometry.y;
    clickArea.geometry.width = clickFrame.geometry.width;
    clickArea.geometry.height = clickFrame.geometry.height;
    clickArea.motion.opacity = 0.0f;
    clickArea.action.onClick = []() {
        std::cout << "Clickable text clicked!\n";
    };
    clickArea.create(window);

    // Pace at exactly 60 fps. Integer 1000 / 60 == 16 would run at
    // roughly 62.5 fps, so keep the fractional part (U20).
    constexpr auto frameTime = std::chrono::microseconds(1000000 / 60);
    auto nextFrame = std::chrono::steady_clock::now();

    while (window.state.running) {
        window.update();
        window.render();

        nextFrame += frameTime;
        const auto now = std::chrono::steady_clock::now();

        if (nextFrame > now)
            std::this_thread::sleep_for(nextFrame - now);
        else
            nextFrame = now; // a slow frame must not build up debt
    }
    window.close();

    // Pixel::Shell::sh();

    return EXIT_SUCCESS;
}
