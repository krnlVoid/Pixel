#include "bench.hpp"

#include "../src/obj/text.hpp"

#include <memory>

namespace {

constexpr char kText[] = "Hello Pixel -- UTF-8"; // 20 Unicode codepoints

std::unique_ptr<Pixel::OBJ::Text> makeText(unsigned int size) {
    auto text = std::make_unique<Pixel::OBJ::Text>(
        40,
        40,
        kText,
        Pixel::OBJ::FontPreset::Inter
    );
    text->style.color = 0xFFFFFFFFu;
    text->setSize(size);
    return text;
}

} // namespace

int main() {
    PixelBench::Buffer buffer;

    for (unsigned int size : {18u, 48u}) {
        PixelBench::benchCold(
            ("text first draw, size " + std::to_string(size)).c_str(),
            1,
            5,
            [=] { return makeText(size); },
            [&](auto& text) {
                buffer.clear();
                text->draw(buffer);
                return PixelBench::checksum(buffer.pixels);
            }
        );

        auto text = makeText(size);

        PixelBench::bench(
            ("text cached draw, size " + std::to_string(size)).c_str(),
            300,
            [&] {
                buffer.clear();
                text->draw(buffer);
                return PixelBench::checksum(buffer.pixels);
            }
        );
    }

    return 0;
}
