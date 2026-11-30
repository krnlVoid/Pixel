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

struct Button : Drawable, public Pixel::LifetimeToken,
                public Pixel::Bindable<Button> {

    // Source-compatible alias for the old global. It forwards to Window's
    // guarded pointer, which is cleared whenever a window is destroyed.
    inline static Window*& activeWindow = Window::Active::window;

    struct Metadata {
        std::string name;
    } metadata;

    struct Bounds {
        int x = 0;
        int y = 0;
        unsigned int width = 100;
        unsigned int height = 100;
    } geometry;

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
        bool smooth = false;       // antialiasing only
        bool smoothResize = false; // opt-in for gentle resize scaling
        Dezimal cornerRadius = 8;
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

    // Structured API: explicit names for the two similarly named flags and
    // for the visibility/enabled state. Definitions live in structured_api.hpp.
    struct Rendering {
        static bool antialiasing(const Button&);
        static void setAntialiasing(Button&, bool);
        static bool resizesSmoothly(const Button&);
        static void setResizeSmoothly(Button&, bool);
    };

    struct View {
        static bool visible(const Button&);
        static void setVisible(Button&, bool);
        static bool enabled(const Button&);
        static void setEnabled(Button&, bool);
    };

    struct Motion {
        Pixel::Rotation rotation;
        Pixel::Scale scale;
        Dezimal opacity = 1;
    } motion;

    struct Binding {
        Window* boundWindow = nullptr;
    } binding;

    Pixel::Transform transform() const {
        Pixel::Transform result;

        result.rotation = motion.rotation;
        result.scale = motion.scale;
        result.opacity = motion.opacity;

        result.pivotX =
            Dezimal(geometry.x) + Dezimal(geometry.width) / 2;
        result.pivotY =
            Dezimal(geometry.y) + Dezimal(geometry.height) / 2;

        return result;
    }

    Button() = default;

    Button(const Button&) = delete;
    Button& operator=(const Button&) = delete;

    // Moving a registered button transfers its window registration. The
    // LifetimeToken move gives the destination a fresh token so animations
    // attached to the old address expire (U16).
    Button(Button&& other) noexcept
        : Drawable(std::move(other)),
          Pixel::LifetimeToken(std::move(other)),
          metadata(std::move(other.metadata)),
          geometry(other.geometry),
          text(std::move(other.text)),
          style(other.style),
          state(other.state),
          action(std::move(other.action)),
          motion(other.motion),
          
          
          binding(other.binding),
          runtime(std::move(other.runtime))
    {
        transferRegistration(binding.boundWindow, &other, this);
    }

    Button& operator=(Button&& other) noexcept {
        if (this == &other)
            return *this;

        if (binding.boundWindow)
            binding.boundWindow->removeObject(this);

        Drawable::operator=(other);
        Pixel::LifetimeToken::operator=(std::move(other));

        metadata = std::move(other.metadata);
        geometry = other.geometry;
        text = std::move(other.text);
        style = other.style;
        state = other.state;
        action = std::move(other.action);
        motion = other.motion;
        
        
        runtime = std::move(other.runtime);
        binding = other.binding;

        transferRegistration(binding.boundWindow, &other, this);
        return *this;
    }

    ~Button() override {
        if (binding.boundWindow)
            binding.boundWindow->removeObject(this);
    }

    void onWindowDestroyed(Window& window) override {
        if (binding.boundWindow == &window)
            binding.boundWindow = nullptr;
    }

    static void setWindow(Window& window) {
        Window::setActiveWindow(window);
    }

    bool create() {
        // Never dereference a stale global default (U12). Window clears
        // its active pointer in the destructor.
        Window* const window = binding.boundWindow ? binding.boundWindow
                                            : Window::Active::window;
        if (!window)
            return false;

        return create(*window);
    }

    bool create(Window& window) {
        binding.boundWindow = &window;
        Window::setActiveWindow(window);
        return window.addObject(this);
    }

    // Independent copy of all settings. The clone is not registered with
    // a window and gets a fresh lifetime token; call create() on it.
    std::unique_ptr<Button> clone() const {
        auto copy = std::make_unique<Button>();

        copy->metadata = metadata;
        copy->geometry = geometry;
        copy->text = text;
        copy->style = style;
        copy->state = state;

        // Transient interaction state belongs to this instance only (U11).
        copy->state.hover = false;
        copy->state.leave = false;
        copy->state.click = false;
        copy->state.lclick = false;
        copy->state.pressed = false;

        copy->action = action;
        copy->motion = motion;
        
        
        copy->config.smoothResize = config.smoothResize;

        return copy;
    }

    void update(Window& window) override {
        const bool wasHover = state.hover;
        const bool wasPressed = state.pressed;
        const bool wasClick = state.click;
        const bool wasLeave = state.leave;

        // The mouse lives in destination space; hit-test in the button's
        // own space so rotation/scale are respected (U13).
        const Pixel::Transform buttonTransform = transform();
        const float mouseX =
            static_cast<float>(window.input.mouseX) + 0.5f;
        const float mouseY =
            static_cast<float>(window.input.mouseY) + 0.5f;

        float localX = 0.0f;
        float localY = 0.0f;

        const bool mapped = buttonTransform.active()
            ? buttonTransform.applyInverse(
                  mouseX, mouseY, localX, localY
              )
            : (localX = mouseX, localY = mouseY, true);

        const Window::ResizeScale hitScale = window.effectiveScale(
            usesSmoothResize()
                ? window.resizeScale()
                : Window::ResizeScale{}
        );

        const double left =
            static_cast<double>(hitScale.positionX(geometry.x));
        const double top =
            static_cast<double>(hitScale.positionY(geometry.y));
        const double right =
            left + hitScale.dimensionX(geometry.width);
        const double bottom =
            top + hitScale.dimensionY(geometry.height);

        state.hover = state.enabled && state.visible && mapped &&
                localX >= left && localX < right &&
                localY >= top && localY < bottom;

        state.leave = wasHover && !state.hover;
        state.lclick = false;

        if (!state.enabled || !state.visible)
            state.pressed = false;

        if (state.enabled && state.visible &&
            state.hover && window.input.mousePressed) {
            state.pressed = true;
        }

        state.click =
            state.pressed && window.input.mouseLeftDown && state.hover;

        if (window.input.mouseReleased) {
            state.lclick = state.pressed && state.hover &&
                           state.enabled && state.visible;
            state.pressed = false;
            state.click = false;

            if (state.lclick && action.onClick)
                action.onClick();
        }

        if (state.hover != wasHover ||
            state.pressed != wasPressed ||
            state.click != wasClick ||
            state.leave != wasLeave)
            invalidate();
    }

    void draw(Window& window) override {
        drawScaled(
            window,
            window.effectiveScale(
                usesSmoothResize()
                    ? window.resizeScale()
                    : Window::ResizeScale{}
            )
        );
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawScaled(Target& target, const Scale& scale = Scale{}) {
        if (!state.visible)
            return;

        // Scaled draws sync before geometry is temporarily transformed; nested
        // draws are already inside a synced parent pass.
        if (Pixel::Bind::drawDepth() == 0 && scale.active())
            Pixel::Bind::sync();

        Pixel::Transform buttonTransform = transform();

        if (scale.active()) {
            buttonTransform.pivotX = scale.decimalX(
                Dezimal(geometry.x) + Dezimal(geometry.width) / 2
            );
            buttonTransform.pivotY = scale.decimalY(
                Dezimal(geometry.y) + Dezimal(geometry.height) / 2
            );
        }

        if (buttonTransform.active()) {
            Pixel::TransformedTarget<Target> adapted(
                target, buttonTransform
            );
            drawImpl(adapted, scale);
            return;
        }

        drawImpl(target, scale);
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawImpl(Target& screen, const Scale& scale = Scale{}) {
        std::uint32_t drawColor = style.color;
        if (!state.enabled)
            drawColor = style.disabledColor;
        else if (state.pressed && state.hover)
            drawColor = style.pressedColor;
        else if (state.hover)
            drawColor = style.hoverColor;

        const int drawX = scale.positionX(geometry.x);
        const int drawY = scale.positionY(geometry.y);
        const unsigned int drawWidth = scale.dimensionX(geometry.width);
        const unsigned int drawHeight = scale.dimensionY(geometry.height);

        OBJ::Shape buttonShape;
        buttonShape.bounds.x = static_cast<unsigned int>(std::max(0, drawX));
        buttonShape.bounds.y = static_cast<unsigned int>(std::max(0, drawY));
        buttonShape.bounds.width = drawWidth;
        buttonShape.bounds.height = drawHeight;
        buttonShape.style.color = drawColor;
        buttonShape.style.smooth = style.smooth;

        const std::int64_t left = std::max<std::int64_t>(0, drawX);
        const std::int64_t top = std::max<std::int64_t>(0, drawY);
        const std::int64_t right = std::min<std::int64_t>(
            Pixel::Detail::targetWidth(screen),
            static_cast<std::int64_t>(drawX) + drawWidth
        );
        const std::int64_t bottom = std::min<std::int64_t>(
            Pixel::Detail::targetHeight(screen),
            static_cast<std::int64_t>(drawY) + drawHeight
        );

        if (style.rounded) {
            // Clip the corner anchors exactly like the rectangular branch
            // so geometry outside the framebuffer cannot overflow (U19).
            if (right > left && bottom > top) {
                const Dezimal radius = clamp(
                    scale.active()
                        ? scale.decimalX(style.cornerRadius)
                        : style.cornerRadius,
                    0,
                    Dezimal(
                        std::min(right - left, bottom - top)
                    ) / 2
                );
                const Dezimal edgeLeft = left;
                const Dezimal edgeTop = top;
                const Dezimal edgeRight = right;
                const Dezimal edgeBottom = bottom;
                buttonShape.bounds.x = static_cast<unsigned int>(left);
                buttonShape.bounds.y = static_cast<unsigned int>(top);
                buttonShape.bounds.width =
                    static_cast<unsigned int>(right - left);
                buttonShape.bounds.height =
                    static_cast<unsigned int>(bottom - top);
                buttonShape.geometry.bodyCorner = {
                    {edgeLeft, edgeTop, radius},
                    {edgeRight, edgeTop, radius},
                    {edgeRight, edgeBottom, radius},
                    {edgeLeft, edgeBottom, radius}
                };
                OBJ::rounded(screen, buttonShape);
            }
        } else {

            if (right > left && bottom > top) {
                buttonShape.bounds.x = static_cast<unsigned int>(left);
                buttonShape.bounds.y = static_cast<unsigned int>(top);
                buttonShape.bounds.width =
                    static_cast<unsigned int>(right - left);
                buttonShape.bounds.height =
                    static_cast<unsigned int>(bottom - top);
                OBJ::rectangle(screen, buttonShape, drawColor);
            }
        }

        const std::string& label =
            text.text.empty() ? metadata.name : text.text;

        if (!label.empty() && text.size > 0) {
            if (!runtime.label)
                runtime.label = std::make_unique<OBJ::Text>(0, 0, label);

            const unsigned int labelSize = scale.dimensionY(text.size);

            runtime.label->setFont(text.font);
            runtime.label->content.value = label;
            runtime.label->style.size = labelSize;

            const auto toInt = [](std::int64_t value) {
                return static_cast<int>(std::clamp<std::int64_t>(
                    value,
                    std::numeric_limits<int>::min(),
                    std::numeric_limits<int>::max()
                ));
            };

            if (text.center) {
                runtime.label->geometry.x = toInt(
                    static_cast<std::int64_t>(drawX) +
                    (static_cast<std::int64_t>(drawWidth) -
                     runtime.label->getWidth()) / 2
                );

                int ascender = 0;
                int descender = 0;

                if (runtime.label->getVerticalMetrics(ascender, descender)) {
                    const int textHeight = ascender - descender;

                    runtime.label->geometry.y = toInt(
                        static_cast<std::int64_t>(drawY) +
                        (static_cast<std::int64_t>(drawHeight) -
                         textHeight) / 2
                    );
                } else {
                    runtime.label->geometry.y = toInt(
                        static_cast<std::int64_t>(drawY) +
                        (static_cast<std::int64_t>(drawHeight) -
                         labelSize) / 2
                    );
                }
            } else {
                runtime.label->geometry.x = toInt(
                    static_cast<std::int64_t>(drawX) +
                    scale.dimensionX(8)
                );

                runtime.label->geometry.y = toInt(
                    static_cast<std::int64_t>(drawY) +
                    std::max<std::int64_t>(
                        0,
                        (static_cast<std::int64_t>(drawHeight) -
                         labelSize) / 2
                    )
                );
            }

            runtime.label->style.color = state.enabled
                ? text.color
                : text.disabledColor;

            runtime.label->draw(screen);
        }

        // Attached children are part of the button's visual subtree. This
        // keeps shell buttons and content buttons consistent with Frame/Shape.
        Pixel::Bind::drawChildren(screen, *this, {}, scale);
    }
private:
    bool usesSmoothResize() const {
        return config.smoothResize || style.smoothResize;
    }

    struct Runtime {
        std::unique_ptr<OBJ::Text> label;
    } runtime;
};

} // namespace Pixel::UI
