#pragma once

#include <color.hpp>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace PixelBench {

struct Buffer {
    static constexpr int width = 800;
    static constexpr int height = 600;

    bool initialized = true;
    std::uint32_t bgColor = Color::RGBA_BLACK;
    std::vector<std::uint32_t> pixels;

    Buffer()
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

template <typename Container>
std::uint64_t checksum(const Container& pixels) {
    std::uint64_t sum = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 997)
        sum += pixels[i];
    return sum;
}

// Reports the median of `samples` independent timing runs. A short warm-up
// fills lazy caches (glyph masks, pooled buffers, branch predictors) so the
// number describes the steady state of an animation loop.
template <typename Fn>
void bench(
    const char* name,
    int repetitions,
    Fn&& fn,
    int samples = 5
) {
    using Clock = std::chrono::steady_clock;

    const int warmup = std::max(1, repetitions / 10);

    for (int i = 0; i < warmup; ++i)
        fn();

    std::vector<double> results;
    results.reserve(static_cast<std::size_t>(samples));

    std::uint64_t sink = 0;

    for (int sample = 0; sample < samples; ++sample) {
        std::uint64_t localSink = 0;
        const auto start = Clock::now();

        for (int i = 0; i < repetitions; ++i)
            localSink += fn();

        const auto end = Clock::now();

        sink += localSink;

        results.push_back(
            std::chrono::duration<double, std::micro>(end - start).count() /
            static_cast<double>(repetitions)
        );
    }

    std::sort(results.begin(), results.end());

    const double median = results[static_cast<std::size_t>(samples / 2)];
    const double minimum = results.front();
    const double maximum = results.back();

    std::printf(
        "%-38s %8.1f us/op  median of %d runs "
        "(min %.1f, max %.1f; sink=%llu)\n",
        name,
        median,
        samples,
        minimum,
        maximum,
        static_cast<unsigned long long>(sink)
    );
}

inline void benchCold(
    const char* name,
    int repetitions,
    int samples,
    auto factory,
    auto operation
) {
    using Clock = std::chrono::steady_clock;

    std::vector<double> results;
    results.reserve(static_cast<std::size_t>(samples));

    std::uint64_t sink = 0;

    for (int sample = 0; sample < samples; ++sample) {
        auto target = factory();

        const auto start = Clock::now();
        std::uint64_t localSink = 0;

        for (int i = 0; i < repetitions; ++i)
            localSink += operation(target);

        const auto end = Clock::now();

        sink += localSink;

        results.push_back(
            std::chrono::duration<double, std::micro>(end - start).count() /
            static_cast<double>(repetitions)
        );
    }

    std::sort(results.begin(), results.end());

    std::printf(
        "%-38s %8.1f us/op  median of %d cold runs "
        "(min %.1f, max %.1f; sink=%llu)\n",
        name,
        results[static_cast<std::size_t>(samples / 2)],
        samples,
        results.front(),
        results.back(),
        static_cast<unsigned long long>(sink)
    );
}

} // namespace PixelBench
