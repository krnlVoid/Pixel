#include "bench.hpp"

#include "../src/obj/obj.hpp"
#include "../src/transformed.hpp"

int main() {
    PixelBench::Buffer buffer;
    constexpr int reps = 300;

    Pixel::OBJ::Shape rectangle;
    rectangle.x = 300;
    rectangle.y = 200;
    rectangle.width = 200;
    rectangle.height = 200;
    rectangle.color = 0xFF336699u;
    rectangle.isFilled = true;

    Pixel::OBJ::Shape circle;
    circle.x = 350;
    circle.y = 250;
    circle.width = 100;
    circle.height = 100;
    circle.color = 0xFFFFCC00u;
    circle.isFilled = true;

    PixelBench::bench("buffer clear 800x600", reps, [&] {
        buffer.clear();
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("rectangle 200x200 opaque", reps, [&] {
        buffer.clear();
        Pixel::OBJ::rectangle(buffer, rectangle, rectangle.color);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=false", reps, [&] {
        buffer.clear();
        circle.smooth = false;
        Pixel::OBJ::circle(buffer, circle);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=true filled", reps, [&] {
        buffer.clear();
        circle.smooth = true;
        circle.isFilled = true;
        Pixel::OBJ::circle(buffer, circle);
        return PixelBench::checksum(buffer.pixels);
    });

    PixelBench::bench("circle 100x100 smooth=true outline", reps, [&] {
        buffer.clear();
        circle.smooth = true;
        circle.isFilled = false;
        Pixel::OBJ::circle(buffer, circle);
        circle.isFilled = true;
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
            Pixel::OBJ::rectangle(adapted, rectangle, rectangle.color);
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
            Pixel::OBJ::rectangle(adapted, rectangle, rectangle.color);
        }

        return PixelBench::checksum(buffer.pixels);
    });

    return 0;
}
