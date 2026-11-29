#pragma once

#include "button.hpp"
#include "../obj/obj.hpp"
#include "../obj/text.hpp"
#include "../lifetime.hpp"
#include "../transform.hpp"
#include "../transformed.hpp"

#include <type_traits>

namespace Pixel::UI {

struct Frame : Drawable, public Pixel::LifetimeToken {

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

    Pixel::Rotation rotation;
    Pixel::Scale scale;
    float opacity = 1.0f;
    float cornerRadius = 0.0f;

    Pixel::Transform transform() const {
        Pixel::Transform result;

        result.rotation = rotation;
        result.scale = scale;
        result.opacity = opacity;

        result.pivotX =
            static_cast<float>(bounds.x) +
            static_cast<float>(bounds.width) / 2.0f;
        result.pivotY =
            static_cast<float>(bounds.y) +
            static_cast<float>(bounds.height) / 2.0f;

        return result;
    }

    Frame(Window& window) {
        window.addObject(this);
    }

    void update(Window&) override {

        if (!state.visible || !state.enabled)
            return;

        if (content.button) {
            content.button->bounds.x = bounds.x;
            content.button->bounds.y = bounds.y;
            content.button->bounds.width = bounds.width;
            content.button->bounds.height = bounds.height;
        }

        if (content.shape) {
            content.shape->x = static_cast<unsigned int>(
                std::max(0, bounds.x)
            );
            content.shape->y = static_cast<unsigned int>(
                std::max(0, bounds.y)
            );
            content.shape->width = bounds.width;
            content.shape->height = bounds.height;
        }
    }

    void draw(Window& window) override {

        if (!state.visible || !state.enabled)
            return;

        const Pixel::Transform frameTransform = transform();

        if (frameTransform.active()) {
            Pixel::TransformedTarget<Window> adapted(
                window, frameTransform
            );
            drawContent(adapted);
            return;
        }

        drawContent(window);
    }

    template <typename Target>
    void drawContent(Target& screen) {

        if (content.text) {
            content.text->x = bounds.x;
            content.text->y = bounds.y;
            content.text->draw(screen);
        }

        drawShape(screen);
    }

    template <typename Target>
    void drawShape(Target& screen) {

        if (!content.shape)
            return;

        // A shape drawn through a frame can still carry its own transform,
        // as long as the frame itself is not transformed.
        if constexpr (std::is_same_v<Target, Window>) {
            const Pixel::Transform shapeTransform =
                content.shape->transform();

            if (shapeTransform.active()) {
                Pixel::TransformedTarget<Window> adapted(
                    screen, shapeTransform
                );
                drawShapeImpl(adapted);
                return;
            }
        }

        drawShapeImpl(screen);
    }

    template <typename Target>
    void drawShapeImpl(Target& screen) {

        switch (content.shapeType) {

            case Content::ShapeType::_auto:
            case Content::ShapeType::rectangle:
                OBJ::rectangle(screen, *content.shape);
                break;

            case Content::ShapeType::circle:
                OBJ::circle(screen, *content.shape);
                break;

            case Content::ShapeType::rounded:
                OBJ::rounded(screen, *content.shape);
                break;
        }
    }
};

} // namespace Pixel::UI
