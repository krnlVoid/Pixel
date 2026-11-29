// include 
#include "../include/pixel.hpp"
#include "../include/color.hpp"

#include <chrono>

inline bool testUI(Pixel::UI::Window& window) {

    static Pixel::OBJ::Shape circle;
    static Pixel::UI::Frame frame(window);
    static Pixel::UI::Animation animation;

    static bool initialized = false;
    static bool hovering = false;

    if (!initialized) {

        circle.color = Color::RGB_RED;
        circle.isFilled = true;

        frame.bounds = { 100, 100, 60, 60 };

        frame.content.shape = &circle;
        frame.content.shapeType =
            Pixel::UI::Frame::Content::ShapeType::circle;

        animation.target.frame = &frame;

        animation.position.startX = 100;
        animation.position.startY = 100;
        animation.position.endX = 500;
        animation.position.endY = 300;

        animation.duration.duration = 2000;
        animation.state.loop = true;

        window.addAnimation(&animation);
        animation.play();

        initialized = true;
    }

    const int centerX = frame.bounds.x + 30;
    const int centerY = frame.bounds.y + 30;

    const int dx = window.mouseX - centerX;
    const int dy = window.mouseY - centerY;

    const bool mouseOver = dx * dx + dy * dy <= 30 * 30;

    if (mouseOver && window.mousePressed) {
        animation.pause(3000);
        hovering = true;
        return true;
    }

    if (animation.isPaused())
        return true;

    if (mouseOver) {
        animation.stop();
        hovering = true;
    }
    else if (hovering) {
        hovering = false;
        animation.play();
    }

    return true;
}

int main(void) {
    Pixel::UI::Window window;

    window.create();

    testUI(window);

    while (window.running) {
        window.update();
        window.render();
    }

    window.close();

    return 0;

    Pixel::Screen screen;
    if (!screen.init()) {
        std::cerr << "Error: screen.init() failed\n";
        return 1;
    }

    // screen.clear(Color::RGB_BLACK);

    Pixel::Shape cube;
    cube.x = 120;
    cube.y = 120;
    cube.height = 100;
    cube.width  = 100;
    cube.color  = Color::RGB_BLUE;
    cube.smooth = true;

    Pixel::Shape ci;
    ci.color = Color::RGB_YELLOW2;
    ci.x = 450;
    ci.y = 450;
    ci.corner[90].radius = 70.0f;
    ci.circleInfluence   = 60;
    ci.height = 150;
    ci.width  = 150;
    ci.isFilled = true;
    ci.smooth   = true;

    Pixel::Shape box;
    box.bodyCorner = {
        {100+490, 100+490, 40},
        {300+490, 100+490, 40},
        {300+490, 250+490, 40},
        {100+490, 250+490, 40}
    };
    box.color = Color::RGB_DARKRED;
    box.isFilled = true;
    box.smooth = true;

    Pixel::OBJ::Text text(300, 100, "Hello, World!");
    text.color = Color::RGBA_WHITE;
    text.size = 24;
    text.draw(screen);

    Pixel::OBJ::rounded(screen, box);

    Pixel::OBJ::circle(screen,ci);

    Pixel::OBJ::rectangle(screen, cube);

    if (!Pixel::IO::render(screen)) {
        std::cerr << "Error: render\n";
        return 1;
    }
    return 0;
}
