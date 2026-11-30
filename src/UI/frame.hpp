#pragma once

#include "button.hpp"
#include "../obj/obj.hpp"
#include "../obj/obj2.hpp"
#include "../obj/text.hpp"
#include "../lifetime.hpp"
#include "../transform.hpp"
#include "../transformed.hpp"
#include "../geometry_scale.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace Pixel::UI {

struct Frame : Drawable, public Pixel::LifetimeToken,
               public Pixel::Bindable<Frame> {

    struct Metadata {
        std::string name;
    } metadata;

    struct Bounds {
        int x = 0;
        int y = 0;
        unsigned int width = 100;
        unsigned int height = 100;
    } geometry;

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
            rounded,
            polygon
        } shapeType = ShapeType::_auto;

    } content;

    // Structured API: object-level access to state and transform. Definitions
    // live in structured_api.hpp; data lives under the named groups above.
    struct View {
        static bool visible(const Frame&);
        static void setVisible(Frame&, bool);
        static bool enabled(const Frame&);
        static void setEnabled(Frame&, bool);
        static Pixel::Transform transform(const Frame&);
    };

    struct Style {
        Dezimal cornerRadius = 0;
    } style;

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

    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;

    Frame(Frame&& other) noexcept
        : Drawable(std::move(other)),
          Pixel::LifetimeToken(std::move(other)),
          metadata(std::move(other.metadata)),
          geometry(other.geometry),
          state(other.state),
          content(other.content),
          style(other.style),
          motion(other.motion),
          binding(other.binding)
    {
        transferRegistration(binding.boundWindow, &other, this);
    }

    Frame& operator=(Frame&& other) noexcept {
        if (this == &other)
            return *this;

        if (binding.boundWindow)
            binding.boundWindow->removeObject(this);

        Drawable::operator=(other);
        Pixel::LifetimeToken::operator=(std::move(other));

        metadata = std::move(other.metadata);
        geometry = other.geometry;
        state = other.state;
        content = other.content;
        style = other.style;
        
        
        
        binding = other.binding;

        transferRegistration(binding.boundWindow, &other, this);
        return *this;
    }

    explicit Frame(Window& window)
        : binding{&window}
    {
        window.addObject(this);
    }

    ~Frame() override {
        if (binding.boundWindow)
            binding.boundWindow->removeObject(this);
    }

    void onWindowDestroyed(Window& window) override {
        if (binding.boundWindow == &window)
            binding.boundWindow = nullptr;
    }

    void update(Window&) override {

        if (!state.visible || !state.enabled)
            return;

        if (content.button) {
            content.button->geometry.x = geometry.x;
            content.button->geometry.y = geometry.y;
            content.button->geometry.width = geometry.width;
            content.button->geometry.height = geometry.height;
        }

        if (content.shape) {
            content.shape->bounds.x = static_cast<unsigned int>(
                std::max(0, geometry.x)
            );
            content.shape->bounds.y = static_cast<unsigned int>(
                std::max(0, geometry.y)
            );
            content.shape->bounds.width = geometry.width;
            content.shape->bounds.height = geometry.height;
        }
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
        if (!state.visible || !state.enabled)
            return;

        // Scaled draws must propagate authored geometry first; drawChildren()
        // deliberately skips syncing until the temporary guards are gone.
        if (Pixel::Bind::drawDepth() == 0 && scale.active())
            Pixel::Bind::sync();

        Pixel::Transform frameTransform = transform();

        if (scale.active()) {
            frameTransform.pivotX = scale.decimalX(
                Dezimal(geometry.x) + Dezimal(geometry.width) / 2
            );
            frameTransform.pivotY = scale.decimalY(
                Dezimal(geometry.y) + Dezimal(geometry.height) / 2
            );
        }

        if (frameTransform.active()) {
            Pixel::TransformedTarget<Target> adapted(
                target, frameTransform
            );
            drawContent(adapted, scale);
            return;
        }

        drawContent(target, scale);
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawContent(Target& screen, const Scale& scale = Scale{}) {

        if (content.text) {
            content.text->geometry.x = geometry.x;
            content.text->geometry.y = geometry.y;

            // Text::draw applies the shared guard itself, so the temporary
            // scaled position/font size is set exactly once.
            content.text->draw(screen, scale);
        }

        drawShape(screen, scale);

        // The button may be owned by the frame instead of being registered
        // with the window separately (U14). Draw it last so an interactive
        // overlay is not hidden by the frame's shape.
        if (content.button && content.button->state.visible) {
            if constexpr (std::is_same_v<Target, Window>)
                content.button->drawScaled(screen, scale);
            else
                content.button->drawImpl(screen, scale);
        }

        // Everything else attached to the frame is drawn here in z-order.
        // Legacy content slots are excluded so they are never drawn twice.
        Pixel::Bind::drawChildren(
            screen, *this,
            {content.text, content.button, content.shape},
            scale
        );
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawShape(Target& screen, const Scale& scale = Scale{}) {

        if (!content.shape)
            return;

        // A shape drawn through a frame can still carry its own transform,
        // as long as the frame itself is not transformed.
        if constexpr (std::is_same_v<Target, Window>) {
            Pixel::Transform shapeTransform = content.shape->transform();

            if (scale.active()) {
                shapeTransform.pivotX = scale.decimalX(
                    Dezimal(content.shape->bounds.x) +
                    Dezimal(content.shape->bounds.width) / 2
                );
                shapeTransform.pivotY = scale.decimalY(
                    Dezimal(content.shape->bounds.y) +
                    Dezimal(content.shape->bounds.height) / 2
                );
            }

            if (shapeTransform.active()) {
                Pixel::TransformedTarget<Window> adapted(
                    screen, shapeTransform
                );
                drawShapeImpl(adapted, scale);
                return;
            }
        }

        drawShapeImpl(screen, scale);
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    void drawShapeImpl(Target& screen, const Scale& scale = Scale{}) {

        if (!content.shape)
            return;

        Pixel::Detail::ShapeGeometryGuard shapeGuard(*content.shape, scale);

        // A polygon carries its own outline; Frame::style.cornerRadius must not
        // replace it with a rounded rectangle. `_auto` picks the polygon as
        // soon as the shape has vertices.
        const bool wantsPolygon =
            content.shapeType == Content::ShapeType::polygon ||
            (content.shapeType == Content::ShapeType::_auto &&
             content.shape->geometry.polygon.size() >= 3);

        // Frame::style.cornerRadius must be visible in the raster even when the
        // shape itself has no corner description (U15).
        if (!wantsPolygon &&
            content.shapeType != Content::ShapeType::circle &&
            std::isfinite(style.cornerRadius) && style.cornerRadius > 0.0f) {

            const int frameX = scale.positionX(geometry.x);
            const int frameY = scale.positionY(geometry.y);
            const unsigned int frameWidth = scale.dimensionX(geometry.width);
            const unsigned int frameHeight = scale.dimensionY(geometry.height);

            const std::int64_t left = std::max<std::int64_t>(0, frameX);
            const std::int64_t top = std::max<std::int64_t>(0, frameY);
            const std::int64_t right = std::min<std::int64_t>(
                Pixel::Detail::targetWidth(screen),
                static_cast<std::int64_t>(frameX) + frameWidth
            );
            const std::int64_t bottom = std::min<std::int64_t>(
                Pixel::Detail::targetHeight(screen),
                static_cast<std::int64_t>(frameY) + frameHeight
            );

            if (right <= left || bottom <= top)
                return;

            const Dezimal radius = clamp(
                scale.active() ? scale.decimalX(style.cornerRadius) : style.cornerRadius,
                0,
                Dezimal(
                    std::min(right - left, bottom - top)
                ) / 2
            );

            OBJ::Shape roundedShape = *content.shape;
            roundedShape.geometry.bodyCorner = {
                {Dezimal(left), Dezimal(top), radius},
                {Dezimal(right), Dezimal(top), radius},
                {Dezimal(right), Dezimal(bottom), radius},
                {Dezimal(left), Dezimal(bottom), radius}
            };
            OBJ::rounded(screen, roundedShape);
            Pixel::Bind::drawChildren(screen, *content.shape, {}, scale);
            return;
        }

        switch (content.shapeType) {

            case Content::ShapeType::_auto:
                if (content.shape->geometry.polygon.size() >= 3)
                    OBJ::polygon(screen, *content.shape);
                else
                    OBJ::rectangle(screen, *content.shape);
                break;

            case Content::ShapeType::rectangle:
                OBJ::rectangle(screen, *content.shape);
                break;

            case Content::ShapeType::circle:
                OBJ::circle(screen, *content.shape);
                break;

            case Content::ShapeType::rounded:
                OBJ::rounded(screen, *content.shape);
                break;

            case Content::ShapeType::polygon:
                OBJ::polygon(screen, *content.shape);
                break;
        }

        Pixel::Bind::drawChildren(screen, *content.shape, {}, scale);
    }

private:
    bool usesSmoothResize() const {
        return config.smoothResize ||
               (content.shape && content.shape->style.smoothResize) ||
               (content.button &&
                (content.button->style.smoothResize ||
                 content.button->config.smoothResize)) ||
               (content.text && content.text->style.smoothResize);
    }
};

} // namespace Pixel::UI
