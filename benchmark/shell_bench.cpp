// Reproducible CPU-only benchmarks for the shell front end.
// The parser/interpreter numbers are CPU-only; the two system-command rows
// intentionally spawn real processes and therefore use fewer repetitions.
#include <shell/shell.hpp>

#include "bench.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

const std::string script =
    "if ($speed >= 60 && $speed < 120) { echo \"fast\" } "
    "else { echo \"slow\" }";

// The shell desktop window is 800x500; keep the draw benchmark at that size.
struct ShellBuffer {
    static constexpr int width = 800;
    static constexpr int height = 500;

    bool initialized = true;
    std::uint32_t bgColor = Color::RGBA_BLACK;
    std::vector<std::uint32_t> pixels;

    ShellBuffer()
        : pixels(
              static_cast<std::size_t>(width) *
              static_cast<std::size_t>(height),
              bgColor
          ) {
    }

    void clear() {
        std::fill(pixels.begin(), pixels.end(), bgColor);
    }

    bool setPixel(unsigned int x, unsigned int y, std::uint32_t color) {
        if (x >= static_cast<unsigned int>(width) ||
            y >= static_cast<unsigned int>(height))
            return true;

        pixels[static_cast<std::size_t>(y) * width + x] = color;
        return true;
    }

    bool getPixel(
        unsigned int x,
        unsigned int y,
        std::uint32_t& color
    ) const {
        if (x >= static_cast<unsigned int>(width) ||
            y >= static_cast<unsigned int>(height))
            return false;

        color = pixels[static_cast<std::size_t>(y) * width + x];
        return true;
    }
};

} // namespace

int main() {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    PixelBench::bench(
        "shell tokenize / if-block",
        20000,
        [&]() -> std::uint64_t {
            return Pixel::Shell::Detail::tokenize(script).size();
        }
    );

    PixelBench::bench(
        "shell tokenize + parse / if-block",
        20000,
        [&]() -> std::uint64_t {
            Pixel::Shell::Detail::Parser parser(
                Pixel::Shell::Detail::tokenize(script),
                script
            );
            return parser.parse().content.statements.size();
        }
    );

    PixelBench::bench(
        "shell execute / if-block builtins",
        10000,
        [&]() -> std::uint64_t {
            Session session;
            session.submit("$speed = 60");
            const SubmitResult result = session.submit(script);
            return result == SubmitResult::Executed ? session.io.output.size() : 0;
        }
    );

    PixelBench::bench(
        "shell execute / help topic",
        5000,
        [&]() -> std::uint64_t {
            Session session;
            const SubmitResult result = session.submit("help commands");
            return result == SubmitResult::Executed ? session.io.output.size() : 0;
        }
    );

    PixelBench::bench(
        "shell execute / real /bin/echo",
        20,
        [&]() -> std::uint64_t {
            Session session;
            const SubmitResult result = session.submit("/bin/echo bench");
            return result == SubmitResult::Executed ? session.io.output.size() : 0;
        },
        3
    );

    PixelBench::bench(
        "shell execute / real pipeline",
        20,
        [&]() -> std::uint64_t {
            Session session;
            const SubmitResult result =
                session.submit("printf 'bench\\n' | grep bench");
            return result == SubmitResult::Executed ? session.io.output.size() : 0;
        },
        3
    );

    ShellBuffer buffer;
    Session viewSession;
    for (int i = 0; i < 40; ++i)
        viewSession.print("benchmark line " + std::to_string(i));

    Pixel::Shell::ShellView view(viewSession);
    view.insertText("ls | grep src");

    PixelBench::bench(
        "shell view draw 800x500 themed",
        1000,
        [&]() -> std::uint64_t {
            buffer.clear();
            view.tick();
            view.drawTo(buffer);
            return PixelBench::checksum(buffer.pixels);
        }
    );

    std::puts("shell benchmarks complete");
    return 0;
}
