#pragma once

#include "window.hpp"
#include "../obj/text.hpp"
#include "../lifetime.hpp"
#include "../transform.hpp"
#include "../transformed.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <limits>
#include <string>

namespace Pixel::UI {

struct Button : Drawable, public Pixel::LifetimeToken {
    inline static Window* activeWindow = nullptr;

    struct Metadata {
        std::string name;
    } metadata;

    struct Bounds {
        int x = 0;
        int y = 0;
        unsigned int width = 100;
        unsigned int height = 100;
    } bounds;

    struct Text {
        std::string text;
        unsigned int size = 18;
        std::uint32_t color = 0xFFFFFFFF;
        std::uint32_t disabledColor = 0xFFBBBBBB;
        bool center = false;
        Pixel::OBJ::FontPreset font = Pixel::OBJ::Text::defaultFont();
    } text;

    struct Style {
        std::uint32_t color = 0xFF000080;
        std::uint32_t hoverColor = 0xFF4169E1;
        std::uint32_t pressedColor = 0xFF27408B;
        std::uint32_t disabledColor = 0xFF555555;
        bool rounded = false;
        bool smooth = false;
        float cornerRadius = 8.0f;
    } style;

    struct State {
        bool hover = false;
        bool leave = false;
        bool click = false;
        bool lclick = false;
        bool pressed = false;
        bool enabled = true;
        bool visible = true;
    } state;

    struct Action {
        std::function<void()> onClick;
    } action;

    Pixel::Rotation rotation;
    Pixel::Scale scale;
    float opacity = 1.0f;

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

    Button() = default;

    static void setWindow(Window& window) {
        activeWindow = &window;
    }

    bool create() {
        Window* window = boundWindow_ ? boundWindow_ : activeWindow;
        if (!window)
            return false;

        return create(*window);
    }

    bool create(Window& window) {
        boundWindow_ = &window;
        activeWindow = &window;
        return window.addObject(this);
    }

    // Independent copy of all settings. The clone is not registered with
    // a window and gets a fresh lifetime token; call create() on it.
    std::unique_ptr<Button> clone() const {
        auto copy = std::make_unique<Button>();

        copy->metadata = metadata;
        copy->bounds = bounds;
        copy->text = text;
        copy->style = style;
        copy->state = state;
        copy->action = action;
        copy->rotation = rotation;
        copy->scale = scale;
        copy->opacity = opacity;

        return copy;
    }

    void update(Window& window) override {
        const bool wasHover = state.hover;

        state.hover = state.enabled && state.visible &&
                static_cast<std::int64_t>(window.mouseX) >= bounds.x &&
                static_cast<std::int64_t>(window.mouseX) <
                    static_cast<std::int64_t>(bounds.x) + bounds.width &&
                static_cast<std::int64_t>(window.mouseY) >= bounds.y &&
                static_cast<std::int64_t>(window.mouseY) <
                    static_cast<std::int64_t>(bounds.y) + bounds.height;

        state.leave = wasHover && !state.hover;
        state.lclick = false;

        if (!state.enabled || !state.visible)
            state.pressed = false;

        if (state.enabled && state.visible &&
            state.hover && window.mousePressed) {
            state.pressed = true;
        }

        state.click =
            state.pressed && window.mouseLeftDown && state.hover;

        if (window.mouseReleased) {
            state.lclick = state.pressed && state.hover &&
                           state.enabled && state.visible;
            state.pressed = false;
            state.click = false;

            if (state.lclick && action.onClick)
                action.onClick();
        }
    }

    void draw(Window& window) override {
        if (!state.visible)
            return;

        const Pixel::Transform buttonTransform = transform();

        if (buttonTransform.active()) {
            Pixel::TransformedTarget<Window> adapted(
                window, buttonTransform
            );
            drawImpl(adapted);
            return;
        }

        drawImpl(window);
    }

    template <typename Target>
    void drawImpl(Target& screen) {
        std::uint32_t drawColor = style.color;
        if (!state.enabled)
            drawColor = style.disabledColor;
        else if (state.pressed && state.hover)
            drawColor = style.pressedColor;
        else if (state.hover)
            drawColor = style.hoverColor;

        OBJ::Shape buttonShape;
        buttonShape.x = static_cast<unsigned int>(std::max(0, bounds.x));
        buttonShape.y = static_cast<unsigned int>(std::max(0, bounds.y));
        buttonShape.width = bounds.width;
        buttonShape.height = bounds.height;
        buttonShape.color = drawColor;
        buttonShape.smooth = style.smooth;

        if (style.rounded) {
            const float radius = std::clamp(
                style.cornerRadius,
                0.0f,
                static_cast<float>(
                    std::min(bounds.width, bounds.height)
                ) / 2.0f
            );
            const float left = static_cast<float>(bounds.x);
            const float top = static_cast<float>(bounds.y);
            const float right = left + static_cast<float>(bounds.width);
            const float bottom = top + static_cast<float>(bounds.height);
            buttonShape.bodyCorner = {
                {left, top, radius},
                {right, top, radius},
                {right, bottom, radius},
                {left, bottom, radius}
            };
            OBJ::rounded(screen, buttonShape);
        } else {
            const std::int64_t left = std::max<std::int64_t>(0, bounds.x);
            const std::int64_t top = std::max<std::int64_t>(0, bounds.y);
            const std::int64_t right = std::min<std::int64_t>(
                screen.width,
                static_cast<std::int64_t>(bounds.x) + bounds.width
            );
            const std::int64_t bottom = std::min<std::int64_t>(
                screen.height,
                static_cast<std::int64_t>(bounds.y) + bounds.height
            );

            if (right > left && bottom > top) {
                buttonShape.x = static_cast<unsigned int>(left);
                buttonShape.y = static_cast<unsigned int>(top);
                buttonShape.width =
                    static_cast<unsigned int>(right - left);
                buttonShape.height =
                    static_cast<unsigned int>(bottom - top);
                OBJ::rectangle(screen, buttonShape, drawColor);
            }
        }

        const std::string& label =
            text.text.empty() ? metadata.name : text.text;

        if (!label.empty() && text.size > 0) {
            if (!runtime.label)
                runtime.label = std::make_unique<OBJ::Text>(0, 0, label);

            runtime.label->setFont(text.font);
            runtime.label->value = label;
            runtime.label->size = text.size;

            const auto toInt = [](std::int64_t value) {
                return static_cast<int>(std::clamp<std::int64_t>(
                    value,
                    std::numeric_limits<int>::min(),
                    std::numeric_limits<int>::max()
                ));
            };

            if (text.center) {
                runtime.label->x = toInt(
                    static_cast<std::int64_t>(bounds.x) +
                    (static_cast<std::int64_t>(bounds.width) -
                     runtime.label->getWidth()) / 2
                );

                int ascender = 0;
                int descender = 0;

                if (runtime.label->getVerticalMetrics(ascender, descender)) {
                    const int textHeight = ascender - descender;

                    runtime.label->y = toInt(
                        static_cast<std::int64_t>(bounds.y) +
                        (static_cast<std::int64_t>(bounds.height) -
                         textHeight) / 2
                    );
                } else {
                    runtime.label->y = toInt(
                        static_cast<std::int64_t>(bounds.y) +
                        (static_cast<std::int64_t>(bounds.height) -
                         text.size) / 2
                    );
                }
            } else {
                runtime.label->x = toInt(
                    static_cast<std::int64_t>(bounds.x) + 8
                );

                runtime.label->y = toInt(
                    static_cast<std::int64_t>(bounds.y) +
                    std::max<std::int64_t>(
                        0,
                        (static_cast<std::int64_t>(bounds.height) -
                         text.size) / 2
                    )
                );
            }

            runtime.label->color = state.enabled
                ? text.color
                : text.disabledColor;

            runtime.label->draw(screen);
        }
    }
private:
    Window* boundWindow_ = nullptr;

    struct Runtime {
        std::unique_ptr<OBJ::Text> label;
    } runtime;
};

} // namespace Pixel::UI
