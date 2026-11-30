#include "../include/pixel.hpp"

#include <cmath>
#include <cstdio>
#include <limits>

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

bool hasPixel(
    const Pixel::UI::Window& window,
    std::uint32_t wanted
) {
    const unsigned int width =
        static_cast<unsigned int>(window.geometry.width);
    const unsigned int height =
        static_cast<unsigned int>(window.geometry.height);

    for (unsigned int y = 0; y < height; ++y) {
        for (unsigned int x = 0; x < width; ++x) {
            if (at(window, x, y) == wanted)
                return true;
        }
    }
    return false;
}

bool hasPartialPixel(const Pixel::UI::Window& window) {
    const unsigned int width =
        static_cast<unsigned int>(window.geometry.width);
    const unsigned int height =
        static_cast<unsigned int>(window.geometry.height);

    for (unsigned int y = 0; y < height; ++y) {
        for (unsigned int x = 0; x < width; ++x) {
            const std::uint32_t color = at(window, x, y);
            if (color != Color::RGBA_BLACK &&
                color != Color::RGBA_RED)
                return true;
        }
    }
    return false;
}

} // namespace

int main() {
    Pixel::UI::Window window(200, 200);
    window.state.initialized = true; // CPU buffer only
    window.framebuffer.bgColor = Color::RGBA_BLACK;
    window.clear();

    Pixel::OBJ::Shape pentagon;
    pentagon.bounds.x = 50;
    pentagon.bounds.y = 50;
    pentagon.bounds.width = 100;
    pentagon.bounds.height = 100;
    pentagon.style.color = Color::RGBA_RED;
    pentagon.style.isFilled = true;
    pentagon.style.smooth = false;

    if (!Pixel::OBJ::regularPolygon(pentagon, 5))
        return fail("regularPolygon(5) returned false");

    if (pentagon.geometry.polygon.size() != 5)
        return fail("pentagon does not have five vertices");

    if (std::abs(pentagon.geometry.polygon[0].x - 0.5f) > 0.0001f ||
        std::abs(pentagon.geometry.polygon[0].y) > 0.0001f)
        return fail("first vertex is not at the top");

    if (Pixel::OBJ::regularPolygon(pentagon, 2) ||
        pentagon.geometry.polygon.size() != 5)
        return fail("invalid side count changed the polygon");

    const Pixel::Transform pivot = pentagon.transform();
    if (std::abs(pivot.pivotX - 100.0f) > 0.001f ||
        std::abs(pivot.pivotY - 100.0f) > 0.001f)
        return fail("polygon transform pivot is not the vertex centroid");

    // Sharp filled pentagon through the new primitive.
    if (!Pixel::OBJ::polygon(window, pentagon))
        return fail("OBJ::polygon() returned false");

    if (at(window, 100, 100) != Color::RGBA_RED)
        return fail("pentagon centre was not filled");

    if (at(window, 50, 50) != Color::RGBA_BLACK)
        return fail("pentagon bounding-box corner was filled");

    // Smooth filled pentagon through the transform-aware dispatcher.
    window.clear();
    pentagon.style.smooth = true;

    if (!Pixel::OBJ::draw(
        window, pentagon, Pixel::OBJ::ShapeType::polygon
    ))
        return fail("OBJ::draw(polygon) returned false");

    if (at(window, 100, 100) != Color::RGBA_RED)
        return fail("smooth pentagon centre was not filled");

    if (!hasPartialPixel(window))
        return fail("smooth pentagon has no antialiased edge pixels");

    // Smooth outline: the inside must stay empty.
    window.clear();
    pentagon.style.smooth = false;
    pentagon.style.isFilled = false;

    if (!Pixel::OBJ::draw(
        window, pentagon, Pixel::OBJ::ShapeType::polygon
    ))
        return fail("outline polygon returned false");

    if (at(window, 100, 100) != Color::RGBA_BLACK)
        return fail("outline filled the pentagon centre");

    if (!hasPixel(window, Color::RGBA_RED))
        return fail("outline drew nothing");

    // Rotation and opacity go through TransformedTarget.
    window.clear();
    pentagon.style.isFilled = true;
    pentagon.style.smooth = true;
    pentagon.motion.rotation.z = 30.0f;
    pentagon.motion.opacity = 0.5f;

    if (!Pixel::OBJ::draw(
        window, pentagon, Pixel::OBJ::ShapeType::polygon
    ))
        return fail("transformed polygon returned false");

    if (!hasPartialPixel(window))
        return fail("transformed polygon did not reach the buffer");

    // Frame integration: polygon points are normalised, so Frame bounds
    // move/scale them. cornerRadius must not replace the polygon.
    Pixel::UI::Window frameWindow(200, 200);
    frameWindow.state.initialized = true;
    frameWindow.framebuffer.bgColor = Color::RGBA_BLACK;
    frameWindow.clear();

    Pixel::OBJ::Shape frameShape;
    frameShape.style.color = Color::RGBA_GREEN;
    frameShape.style.isFilled = true;
    Pixel::OBJ::regularPolygon(frameShape, 6);

    Pixel::UI::Frame frame(frameWindow);
    frame.geometry = {50, 50, 100, 100};
    frame.content.shape = &frameShape;
    frame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::polygon;
    frame.style.cornerRadius = 20.0f;
    frame.update(frameWindow);
    frame.draw(frameWindow);

    if (at(frameWindow, 100, 100) != Color::RGBA_GREEN)
        return fail("frame polygon centre was not filled");

    if (at(frameWindow, 50, 50) != Color::RGBA_BLACK)
        return fail("frame polygon bounding-box corner was filled");

    // _auto picks a polygon as soon as the shape has vertices.
    frameWindow.clear();
    frame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::_auto;
    frame.draw(frameWindow);

    if (at(frameWindow, 100, 100) != Color::RGBA_GREEN)
        return fail("_auto did not draw the polygon");

    if (at(frameWindow, 50, 50) != Color::RGBA_BLACK)
        return fail("_auto fell back to a rectangle");

    // Pixel::OBJ::Polygon is a Shape: inherited fields, OBJ::draw(), Frame
    // integration and animation work exactly like for any other shape.
    Pixel::OBJ::Polygon poly;
    poly.style.color = Color::RGBA_BLUE;
    poly.style.smooth = false;

    if (poly.valid())
        return fail("empty Polygon reported valid");

    if (!poly.regular(6, 100.0f, 100.0f, 40.0f) ||
        poly.geometry.polygon.size() != 6)
        return fail("Polygon::regular() failed");

    if (!poly.contains(100.0f, 100.0f) ||
        poly.contains(10.0f, 10.0f))
        return fail("Polygon::contains() disagrees with the hexagon");

    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;

    poly.extents(minX, minY, maxX, maxY);

    // A hexagon inscribed in radius 40 reaches y = 60..140, while its
    // horizontal extent is a little smaller.
    if (std::abs(minY - 60.0f) > 0.01f ||
        std::abs(maxY - 140.0f) > 0.01f ||
        minX <= 60.0f || maxX >= 140.0f ||
        maxX - minX < 60.0f)
        return fail("Polygon::bounds() returned the wrong box");

    if (poly.add(std::numeric_limits<float>::quiet_NaN(), 0.0f))
        return fail("Polygon::add() accepted NaN");

    window.clear();

    if (!poly.draw(window))
        return fail("Polygon::draw() failed");

    if (at(window, 100, 100) != Color::RGBA_BLUE)
        return fail("Polygon centre was not filled");

    if (at(window, 10, 10) != Color::RGBA_BLACK)
        return fail("Polygon drew outside its bounds");

    // Manual silhouette: build the points directly via Shape::polygon/add().
    poly.clear();
    poly.bounds.x = 60;
    poly.bounds.y = 60;
    poly.bounds.width = 80;
    poly.bounds.height = 80;

    const float manualPoints[][2] = {
        {0.5f, 0.0f}, {0.65f, 0.35f}, {1.0f, 0.5f},
        {0.65f, 0.65f}, {0.5f, 1.0f}, {0.35f, 0.65f},
        {0.0f, 0.5f}, {0.35f, 0.35f}
    };

    for (const auto& point : manualPoints) {
        if (!poly.add(point[0], point[1]))
            return fail("Polygon::add() rejected a valid point");
    }

    if (poly.geometry.polygon.size() != 8 ||
        !poly.contains(100.0f, 100.0f))
        return fail("manual polygon points were not stored correctly");

    poly.style.smooth = true;
    poly.motion.rotation.z = 30.0f;
    poly.motion.opacity = 0.8f;
    window.clear();

    if (!Pixel::OBJ::draw(window, poly) || !hasPartialPixel(window))
        return fail("transformed smooth manual Polygon drew nothing");

    // toShape() keeps the geometry for Frame integration.
    poly.motion.rotation.z = 0.0f;
    poly.motion.opacity = 1.0f;
    poly.style.smooth = false;

    Pixel::OBJ::Shape converted = poly.toShape();

    if (converted.geometry.polygon.size() != 8 || converted.bounds.width == 0 ||
        converted.bounds.height == 0)
        return fail("Polygon::toShape() lost vertices");

    frameWindow.clear();
    Pixel::UI::Frame convertedFrame(frameWindow);
    convertedFrame.geometry = {50, 50, 100, 100};
    convertedFrame.content.shape = &converted;
    convertedFrame.content.shapeType =
        Pixel::UI::Frame::Content::ShapeType::polygon;
    convertedFrame.update(frameWindow);
    convertedFrame.draw(frameWindow);

    if (at(frameWindow, 100, 100) != Color::RGBA_BLUE)
        return fail("Frame did not draw Polygon::toShape() geometry");

    // Fallback: one broken vertex must not discard an otherwise valid shape.
    poly.clear();
    poly.bounds = {60, 60, 80, 80};
    poly.style.color = Color::RGBA_CYAN;

    if (!poly.add(0.0f, 0.0f) || !poly.add(1.0f, 0.0f) ||
        !poly.add(1.0f, 1.0f) || !poly.add(0.0f, 1.0f))
        return fail("could not build a fallback polygon");

    // A point beyond the rasteriser's int range gets clamped instead of
    // throwing the whole shape away.
    poly.geometry.polygon[1].x = Dezimal(1'000'000'000'000LL);

    window.clear();

    if (!poly.draw(window) ||
        at(window, 100, 100) != Color::RGBA_CYAN)
        return fail("a single unusable vertex broke the whole polygon");

    // Regression: Run must animate Shape-derived types, not only exact Shape.
    poly.motion.rotation.z = 0.0f;

    Pixel::UI::Animation rotationAnim;
    rotationAnim.rotation = {
        true, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 90.0f
    };
    rotationAnim.timing.duration = 0;

    Pixel::UI::Run run(window);
    run << poly << rotationAnim;

    if (std::abs(poly.motion.rotation.z - 90.0f) > 0.01f)
        return fail("Run did not animate Shape-derived Polygon");

    poly.clear();

    if (poly.valid() || !poly.geometry.polygon.empty())
        return fail("Polygon::clear() did not reset vertices");

    std::puts("OK");
    return 0;
}
