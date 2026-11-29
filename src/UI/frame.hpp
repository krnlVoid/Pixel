#pragma once

#include "button.hpp"
#include "../obj/obj.hpp"
#include "../obj/text.hpp"

namespace Pixel::UI {

struct Frame : Drawable {

    struct Metadata {
        std::string name;
    } metadata;

    struct Bounds {
        int x = 0;
        int y = 0;
        unsigned int width = 100;
        unsigned int height = 100;
    } bounds;

    struct State {
        bool visible = true;
        bool enabled = true;
    } state;

    struct Content {
        OBJ::Text* text = nullptr;
        UI::Button* button = nullptr;
        OBJ::Shape* shape = nullptr;

        enum class ShapeType {
            _auto,
            circle,
            rectangle,
            rounded
        } shapeType = ShapeType::_auto;

    } content;

    Frame(Window& window) {
        window.addObject(this);
    }

    void update(Window& window) override {

        if (!state.visible || !state.enabled)
            return;

        if (content.button) {
            content.button->bounds.x = bounds.x;
            content.button->bounds.y = bounds.y;
            content.button->bounds.width = bounds.width;
            content.button->bounds.height = bounds.height;
        }

        if (content.shape) {
            content.shape->x = bounds.x;
            content.shape->y = bounds.y;
            content.shape->width = bounds.width;
            content.shape->height = bounds.height;
        }
    }

    void draw(Window& window) override {

        if (!state.visible || !state.enabled)
            return;

        if (content.text) {
            content.text->x = bounds.x;
            content.text->y = bounds.y;
            content.text->draw(window);
        }

        if (content.shape) {
            switch (content.shapeType) {

                case Content::ShapeType::_auto:
                case Content::ShapeType::rectangle:
                    OBJ::rectangle(window, *content.shape);
                    break;

                case Content::ShapeType::circle:
                    OBJ::circle(window, *content.shape);
                    break;

                case Content::ShapeType::rounded:
                    OBJ::rounded(window, *content.shape);
                    break;
            }
        }
    }
};

} // namespace Pixel::UI
