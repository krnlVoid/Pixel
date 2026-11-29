// include
#include "../include/pixel.hpp"
#include "../include/color.hpp"

// The shell is header-only: call Pixel::Shell::sh() / _sh() from any main.cpp.

int main() {
    Pixel::Shell::sh();

    Pixel::UI::Window window(800, 600);

    if (!window.init())
        return EXIT_FAILURE;

    if (!window.create())
        return EXIT_FAILURE;

    window.setName("Pixel Animation");

    // Font presets: Inter (default), JetBrainsMono, Sans, Mono, Serif.
    // Bundled in fonts/; DejaVu Sans is used automatically if one is missing.
    Pixel::OBJ::Text::setDefaultFont(Pixel::OBJ::FontPreset::Inter);

    Pixel::UI::Run run(window);

    // --------------------------------------------------------
    // FRAME + TEXT
    // --------------------------------------------------------

    Pixel::OBJ::Text text(
        0, 0, "Hällo Pixel — UTF-8", Pixel::OBJ::FontPreset::Inter
    );
    text.color = Color::RGBA_WHITE;

    Pixel::UI::Frame frame(window);
    frame.bounds = {40, 40, 200, 60};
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
    frameAnim.duration = 5000;
    frameAnim.loop = true;

    run << frame << frameAnim;

    // --------------------------------------------------------
    // BUTTON
    // --------------------------------------------------------

    Pixel::UI::Button button;
    button.metadata.name = "Klick";
    button.style.rounded = true;
    button.style.smooth  = true;
    button.text.center = true;
    button.text.font = Pixel::OBJ::FontPreset::JetBrainsMono;
    button.bounds = {40, 140, 160, 50};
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
    buttonAnim.duration = 6000;
    buttonAnim.loop = true;

    run << button << buttonAnim;

    // --------------------------------------------------------
    // SHAPE 
    // --------------------------------------------------------

    Pixel::OBJ::Shape shape;
    shape.color = Color::RGBA_YELLOW;
    shape.isFilled = true;
    shape.smooth = true;

    Pixel::UI::Frame shapeFrame(window);
    shapeFrame.bounds = {40, 240, 100, 100};
    shapeFrame.content.shape = &shape;

    Pixel::UI::Animation shapeAnim;
    shapeAnim.position = {true, 40, 240, 600, 500};
    shapeAnim.size = {true, 100, 100, 180, 180};
    shapeAnim.color = {true, Color::RGBA_YELLOW2, Color::RGBA_WHITE};
    shapeAnim.cornerRadius = {true, 0.0f, 20.0f};
    shapeAnim.rotation = {true, 0, 0, 0, 0, 0, 180};
    shapeAnim.scale = {true, 1, 1, 2.0f, 2.0f};
    shapeAnim.opacity = {true, 1.0f, 0.2f};
    shapeAnim.duration = 3000;
    shapeAnim.loop = true;

    run << shape << shapeAnim;

    // --------------------------------------------------------
    // CLICKABLE TEXT (Frame + fully transparent Button)
    // --------------------------------------------------------

    Pixel::OBJ::Text clickText(
        648, 556, "GOOD DAY", Pixel::OBJ::FontPreset::Inter
    );
    clickText.color = Color::RGBA_WHITE;
    clickText.size = 18;

    Pixel::UI::Frame clickFrame(window);
    clickFrame.bounds = {640, 550, 140, 32};
    clickFrame.content.text = &clickText;

    Pixel::UI::Button clickArea;
    clickFrame.content.button = &clickArea;
    clickArea.metadata.name.clear();
    clickArea.text.text.clear();
    clickArea.text.size = 0;
    clickArea.bounds.x = clickFrame.bounds.x;
    clickArea.bounds.y = clickFrame.bounds.y;
    clickArea.bounds.width = clickFrame.bounds.width;
    clickArea.bounds.height = clickFrame.bounds.height;
    clickArea.opacity = 0.0f;
    clickArea.action.onClick = []() {
        std::cout << "Clickable text clicked!\n";
    };
    clickArea.create(window);

    // Without pacing the loop would run as fast as the CPU allows and burn
    // 100 % even when there is nothing new to show.
    constexpr Uint32 targetFrameMs = 1000 / 60;

    while (window.running) {
        const Uint32 frameStart = SDL_GetTicks();

        window.update();
        window.render();

        const Uint32 spent = SDL_GetTicks() - frameStart;

        if (spent < targetFrameMs)
            SDL_Delay(targetFrameMs - spent);
    }

    window.close();
    return EXIT_SUCCESS;
}
