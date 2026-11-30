#include "bench.hpp"

#include "../src/obj/obj.hpp"
#include "../src/transformed.hpp"

int main() {
    PixelBench::Buffer buffer;
    constexpr int reps = 300;

    Pixel::OBJ::Shape rectangle;
    rectangle.bounds.x = 300;
    rectangle.bounds.y = 200;
    rectangle.bounds.width = 200;
    rectangle.bounds.height = 200;
    rectangle.style.color = 0xFF336699u;
    rectangle.style.isFilled = true;

    Pixel::OBJ::Shape circle;
    circle.bounds.x = 350;
    circle.bounds.y = 250;
    circle.bounds.width = 100;
    circle.bounds.height = 100;
    circle.style.color = 0xFFFFCC00u;
    circle.style.isFilled = true;

    PixelBench::bench("buffer clear 800x600", reps, [&] {
        buffer.clear();
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("rectangle 200x200 opaque", reps, [&] {
        buffer.clear();
        Pixel::OBJ::rectangle(buffer, rectangle, rectangle.style.color);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=false", reps, [&] {
        buffer.clear();
        circle.style.smooth = false;
        Pixel::OBJ::circle(buffer, circle);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=true filled", reps, [&] {
        buffer.clear();
        circle.style.smooth = true;
        circle.style.isFilled = true;
        Pixel::OBJ::circle(buffer, circle);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=true outline", reps, [&] {
        buffer.clear();
        circle.style.smooth = true;
        circle.style.isFilled = false;
        Pixel::OBJ::circle(buffer, circle);
        circle.style.isFilled = true;
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("transform rotate45 scale1.5", reps, [&] {
        buffer.clear();

        Pixel::Transform transform;
        transform.rotation.z = 45.0f;
        transform.scale.x = 1.5f;
        transform.scale.y = 1.5f;
        transform.pivotX = 400.0f;
        transform.pivotY = 300.0f;

        {
            Pixel::TransformedTarget<PixelBench::Buffer> adapted(
                buffer, transform
            );
            Pixel::OBJ::rectangle(adapted, rectangle, rectangle.style.color);
        }

        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("transform opacity0.5", reps, [&] {
        buffer.clear();

        Pixel::Transform transform;
        transform.opacity = 0.5f;
        transform.pivotX = 400.0f;
        transform.pivotY = 300.0f;

        {
            Pixel::TransformedTarget<PixelBench::Buffer> adapted(
                buffer, transform
            );
            Pixel::OBJ::rectangle(adapted, rectangle, rectangle.style.color);
        }

        return PixelBench::checksum(buffer.pixels);
    });

    return 0;
}
