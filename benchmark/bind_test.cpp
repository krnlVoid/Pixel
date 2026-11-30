#include "../include/pixel.hpp"

#include <cstdio>
#include <memory>

namespace {

int fail(const char* what) {
    std::printf("FAIL: %s\n", what);
    return 1;
}

std::uint32_t at(
    const Pixel::UI::Window& window,
    unsigned int x,
    unsigned int y
) {
    std::uint32_t color = 0;
    window.getPixel(x, y, color);
    return color;
}

const Pixel::Bind::Edge* findEdge(
    const void* parent,
    const void* child
) {
    for (const auto& edge : Pixel::Bind::registry()) {
        if (edge.parent == parent && edge.child == child)
            return &edge;
    }
    return nullptr;
}

} // namespace

int main() {
    Pixel::UI::Window window(200, 200);
    window.state.initialized = true;
    window.framebuffer.bgColor = Color::RGBA_BLACK;

    // ---------------------------------------------------------------
    // Bind text to a polygon (the original report case).
    // ---------------------------------------------------------------
    Pixel::OBJ::Shape polygon;
    polygon.bounds.x = 50;
    polygon.bounds.y = 50;
    polygon.bounds.width = 100;
    polygon.bounds.height = 100;
    polygon.style.color = Color::RGBA_RED;
    if (!Pixel::OBJ::regularPolygon(polygon, 5))
        return fail("regularPolygon(5) failed");

    Pixel::OBJ::Text text(0, 0, "bound");
    Pixel::Bind::Placement textPlacement;
    textPlacement.anchorX = 0;
    textPlacement.anchorY = 0;
    textPlacement.offsetX = 60;
    textPlacement.offsetY = 60;
    textPlacement.zOrder = 7;

    if (!polygon.attach(text, textPlacement))
        return fail("polygon.attach(text) failed");
    if (!text.isAttached() || polygon.attachedCount() != 1)
        return fail("attachment state is wrong");

    const auto* textEdge = findEdge(&polygon, &text);
    if (!textEdge ||
        textEdge->childKind != Pixel::Bind::Kind::text ||
        textEdge->placement.zOrder != 7)
        return fail("text edge metadata is wrong");

    // attach() applies the placement immediately; it is not a temporary
    // draw-time override any more.
    if (text.geometry.x != 110 || text.geometry.y != 110)
        return fail("attached text did not get its host-relative position");

    window.clear();
    if (!Pixel::OBJ::draw(
        window, polygon, Pixel::OBJ::ShapeType::polygon
    ))
        return fail("drawing attached polygon failed");
    if (text.geometry.x != 110 || text.geometry.y != 110)
        return fail("attached text position was not persistent");

    // ---------------------------------------------------------------
    // Shape an Shape: Position, zOrder, Detach.
    // ---------------------------------------------------------------
    Pixel::OBJ::Shape green;
    green.bounds.width = 20;
    green.bounds.height = 20;
    green.style.color = Color::RGBA_GREEN;

    Pixel::OBJ::Shape blue;
    blue.bounds.width = 20;
    blue.bounds.height = 20;
    blue.style.color = Color::RGBA_BLUE;

    Pixel::Bind::Placement centred;
    centred.anchorX = 0.5;
    centred.anchorY = 0.5;
    centred.zOrder = 1;

    if (!polygon.attach(green, centred))
        return fail("polygon.attach(green) failed");

    centred.zOrder = 2;
    if (!polygon.attach(blue, centred))
        return fail("polygon.attach(blue) failed");
    if (polygon.attachedCount() != 3)
        return fail("attachedCount() does not include all children");

    window.clear();
    Pixel::OBJ::draw(window, polygon, Pixel::OBJ::ShapeType::polygon);
    if (at(window, 100, 100) != Color::RGBA_BLUE)
        return fail("higher zOrder child was not drawn last");

    if (!polygon.detach(blue))
        return fail("polygon.detach(blue) failed");

    window.clear();
    Pixel::OBJ::draw(window, polygon, Pixel::OBJ::ShapeType::polygon);
    if (at(window, 100, 100) != Color::RGBA_GREEN)
        return fail("detached child was still drawn");

    // ---------------------------------------------------------------
    // Frame attach: the existing content concept remains usable.
    // ---------------------------------------------------------------
    Pixel::UI::Frame frame(window);
    frame.geometry = {0, 0, 80, 80};

    Pixel::OBJ::Shape frameChild;
    frameChild.bounds.width = 20;
    frameChild.bounds.height = 20;
    frameChild.style.color = Color::RGBA_BLUE;

    if (!frame.attach(frameChild, centred))
        return fail("frame.attach(shape) failed");

    window.clear();
    frame.draw(window);
    if (at(window, 40, 40) != Color::RGBA_BLUE)
        return fail("frame attachment was not drawn");

    // ---------------------------------------------------------------
    // Button attach: metadata only; the button needs an SDL window.
    // ---------------------------------------------------------------
    Pixel::UI::Button button;
    button.geometry = {10, 10, 60, 20};
    if (!frame.attach(button, centred) || !button.isAttached())
        return fail("frame.attach(button) failed");
    if (findEdge(&frame, &button) == nullptr)
        return fail("button edge is missing");

    // Buttons are hosts too (shell buttons included).
    Pixel::OBJ::Shape badge;
    badge.bounds.width = 4;
    badge.bounds.height = 4;

    Pixel::Bind::Placement badgePlace;
    badgePlace.anchorX = 0;
    badgePlace.anchorY = 0;
    badgePlace.offsetX = 2;
    badgePlace.offsetY = 3;

    if (!button.attach(badge, badgePlace))
        return fail("button.attach(badge) failed");
    if (badge.bounds.x != 12 || badge.bounds.y != 33)
        return fail("button child was not synced");

    // ---------------------------------------------------------------
    // Nested attachment: a grandchild follows the root host's movement.
    // ---------------------------------------------------------------
    Pixel::OBJ::Shape nested;
    nested.bounds.width = 6;
    nested.bounds.height = 6;
    nested.style.color = Color::RGBA_WHITE;

    Pixel::Bind::Placement nestedPlace;
    nestedPlace.anchorX = 0;
    nestedPlace.anchorY = 0;
    nestedPlace.offsetX = 5;
    nestedPlace.offsetY = 5;

    if (!text.attach(nested, nestedPlace))
        return fail("text.attach(nested) failed");
    if (nested.bounds.x != 115 || nested.bounds.y != 115)
        return fail("nested child was not synced at attach time");

    polygon.bounds.x = 150;
    polygon.bounds.y = 70;
    Pixel::Bind::sync();

    if (text.geometry.x != 210 || text.geometry.y != 130)
        return fail("attached text did not follow the host's movement");
    if (nested.bounds.x != 215 || nested.bounds.y != 135)
        return fail("nested child did not follow the host's movement");

    // Cycles would make propagation order ambiguous.
    if (nested.attach(polygon))
        return fail("attachment cycle was accepted");
    if (polygon.attach(polygon))
        return fail("self attachment was accepted");

    // ---------------------------------------------------------------
    // Lifetime: a destroyed child disappears automatically.
    // ---------------------------------------------------------------
    {
        auto temporary = std::make_unique<Pixel::OBJ::Shape>();
        temporary->bounds.width = 10;
        temporary->bounds.height = 10;
        temporary->style.color = Color::RGBA_CYAN;
        if (!polygon.attach(*temporary, centred))
            return fail("polygon.attach(temporary) failed");
        if (polygon.attachedCount() != 3)
            return fail("temporary child was not registered");
    }

    Pixel::Bind::prune();
    if (polygon.attachedCount() != 2)
        return fail("expired child was not pruned");

    // ---------------------------------------------------------------
    // Detach freezes the child at its last synced position.
    // ---------------------------------------------------------------
    if (!polygon.detach(text))
        return fail("polygon.detach(text) failed");

    polygon.bounds.x = 50;
    polygon.bounds.y = 50;
    Pixel::Bind::sync();

    if (text.geometry.x != 210 || text.geometry.y != 130)
        return fail("detached child still followed the old host");
    if (nested.bounds.x != 215 || nested.bounds.y != 135)
        return fail("detached subtree still followed the old host");

    // ---------------------------------------------------------------
    // Cache invalidation: changing a placement must redraw a static scene.
    // ---------------------------------------------------------------
    {
        Pixel::UI::Window cacheWindow(80, 80);
        cacheWindow.state.initialized = true;
        cacheWindow.framebuffer.bgColor = Color::RGBA_BLACK;

        Pixel::UI::Frame host(cacheWindow);
        host.geometry.x = 10;
        host.geometry.y = 10;
        host.geometry.width = 50;
        host.geometry.height = 50;

        Pixel::OBJ::Shape child;
        child.bounds.width = 4;
        child.bounds.height = 4;
        child.style.color = Color::RGBA_WHITE;

        Pixel::Bind::Placement first;
        first.anchorX = 0;
        first.anchorY = 0;
        first.offsetX = 5;
        first.offsetY = 5;
        if (!host.attach(child, first))
            return fail("host.attach(child) failed");

        cacheWindow.render();
        if (at(cacheWindow, 15, 15) != Color::RGBA_WHITE)
            return fail("static cache did not rasterise the attached child");

        Pixel::Bind::Placement moved = first;
        moved.offsetX = 25;
        moved.offsetY = 25;
        if (!host.attach(child, moved))
            return fail("host.attach(child, moved) failed");

        cacheWindow.render();
        if (at(cacheWindow, 15, 15) == Color::RGBA_WHITE)
            return fail("static cache kept the old child position");
        if (at(cacheWindow, 35, 35) != Color::RGBA_WHITE)
            return fail("static cache did not rasterise the moved child");
    }

    // Fallback: unknown host types with a grouped geometry still expose real
    // bounds to the bind layer.
    {
        struct CustomHost : Pixel::LifetimeToken {
            struct Geometry {
                int x = 10;
                int y = 10;
                unsigned int width = 60;
                unsigned int height = 40;
            } geometry;
        } customHost;

        Pixel::OBJ::Shape customChild;
        customChild.bounds.width = 4;
        customChild.bounds.height = 4;
        Pixel::Bind::Placement customPlacement;
        customPlacement.anchorX = 0;
        customPlacement.anchorY = 0;
        customPlacement.offsetX = 2;
        customPlacement.offsetY = 3;

        if (!Pixel::Bind::attach(customHost, customChild, customPlacement))
            return fail("unknown host type could not be attached");
        if (customChild.bounds.x != 12 || customChild.bounds.y != 13)
            return fail("unknown host geometry was not used as bounds");
    }

    std::printf("bind test OK\n");
    return 0;
}
