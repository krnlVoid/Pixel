
#ifndef PIXEL_IO_SCREEN_HPP
#define PIXEL_IO_SCREEN_HPP

// include
#include "../../include/help.hpp"

#include <vector>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <iostream>
#include <algorithm>

namespace _Screen {

class Init;

struct Screen_ {
    unsigned int width = 0;
    unsigned int height = 0;
    unsigned int bitsPerPixel = 0;

    bool initialized = false;
    bool isDISPLAY_TTY = true;

    Screen_();
    ~Screen_();

    bool init();

    bool setPixel(
        unsigned int _x,
        unsigned int _y,
        uint32_t _color
    );

    // Read pixel
    bool getPixel(
        unsigned int _x,
        unsigned int _y,
        uint32_t& _color
    );

    bool clear(uint32_t color);

private:
    std::unique_ptr<Init> initializer_;
};


class Init {
public:

    Init(Screen_& _sinfo) {
        _sinfo.initialized = false;

        if (!frameBuffer.init())
            return;

        _sinfo.width = frameBuffer.width();
        _sinfo.height = frameBuffer.height();
        _sinfo.bitsPerPixel = frameBuffer.bitsPerPixel();

        _sinfo.initialized = true;
    }

    bool setPixel(
        unsigned int _x,
        unsigned int _y,
        uint32_t _color
    ) {
        return frameBuffer.setPixel(_x, _y, _color);
    }

    bool clear(uint32_t color) {
        return frameBuffer.clear(color);
    }

    bool getPixel(
        unsigned int _x,
        unsigned int _y,
        uint32_t& _color
    ) {
        return frameBuffer.getPixel(_x, _y, _color);
    }

private:

    struct FrameBuffer {

        int fd_ = -1;

        fb_var_screeninfo screenInfo_{};
        fb_fix_screeninfo fixedInfo_{};

        void* framebuffer_ = nullptr;

        std::size_t mappingSize_ = 0;
        std::size_t bytesPerPixel_ = 0;

        unsigned int width_ = 0;
        unsigned int height_ = 0;

        // Channel conversion tables. setPixel() used to do four multiply
        // and divide operations per pixel; now it is four array lookups.
        std::array<std::uint32_t, 256> redLUT_{};
        std::array<std::uint32_t, 256> greenLUT_{};
        std::array<std::uint32_t, 256> blueLUT_{};
        std::array<std::uint32_t, 256> alphaLUT_{};

        std::array<std::uint8_t, 256> redTo8_{};
        std::array<std::uint8_t, 256> greenTo8_{};
        std::array<std::uint8_t, 256> blueTo8_{};

        std::uint32_t lastColor_ = 0;
        std::uint32_t lastPacked_ = 0;
        bool hasLastColor_ = false;


        // ====================================================
        // INITIALIZE
        // ====================================================

        void buildLUTs() {
            auto forward = [](
                const fb_bitfield& field,
                std::array<std::uint32_t, 256>& table,
                bool alphaMode = false
            ) {
                const std::uint64_t mask =
                    (std::uint64_t{1} << field.length) - 1;

                for (unsigned int value = 0; value < 256; ++value) {
                    const unsigned int channel =
                        alphaMode && value == 0 ? 255u : value;

                    table[value] = static_cast<std::uint32_t>(
                        ((static_cast<std::uint64_t>(channel) * mask + 127) /
                         255) << field.offset
                    );
                }
            };

            forward(screenInfo_.red, redLUT_);
            forward(screenInfo_.green, greenLUT_);
            forward(screenInfo_.blue, blueLUT_);
            forward(screenInfo_.transp, alphaLUT_, true);

            auto reverse = [](
                const fb_bitfield& field,
                std::array<std::uint8_t, 256>& table
            ) {
                table.fill(0);

                if (field.length == 0 || field.length > 8)
                    return;

                const std::uint64_t maximum =
                    (std::uint64_t{1} << field.length) - 1;

                for (std::uint64_t value = 0; value <= maximum; ++value)
                    table[value] = static_cast<std::uint8_t>(
                        (value * 255 + maximum / 2) / maximum
                    );
            };

            reverse(screenInfo_.red, redTo8_);
            reverse(screenInfo_.green, greenTo8_);
            reverse(screenInfo_.blue, blueTo8_);

            hasLastColor_ = false;
        }

        std::uint32_t packColor(std::uint32_t color) {
            if (hasLastColor_ && color == lastColor_)
                return lastPacked_;

            const std::uint32_t packed =
                redLUT_[(color >> 16) & 0xFFu] |
                greenLUT_[(color >> 8) & 0xFFu] |
                blueLUT_[color & 0xFFu] |
                alphaLUT_[(color >> 24) & 0xFFu];

            lastColor_ = color;
            lastPacked_ = packed;
            hasLastColor_ = true;
            return packed;
        }

        static std::uint8_t toChannel(
            const fb_bitfield& field,
            std::uint64_t value,
            const std::array<std::uint8_t, 256>& table
        ) {
            if (field.length == 0)
                return 0;

            const std::uint64_t maximum =
                (std::uint64_t{1} << field.length) - 1;

            if (field.length <= 8)
                return table[value & 0xFFu];

            return static_cast<std::uint8_t>(
                (value * 255 + maximum / 2) / maximum
            );
        }

        bool init() {

            fd_ = open("/dev/fb0", O_RDWR);

            if (fd_ == -1) {
                std::perror("Could not open /dev/fb0");
                return false;
            }

            if (
                ioctl(fd_, FBIOGET_VSCREENINFO, &screenInfo_) == -1 ||
                ioctl(fd_, FBIOGET_FSCREENINFO, &fixedInfo_) == -1
            ) {
                std::perror("Could not read framebuffer information");
                close();
                return false;
            }

            if (
                screenInfo_.bits_per_pixel == 0 ||
                screenInfo_.bits_per_pixel % 8 != 0 ||
                screenInfo_.bits_per_pixel > 32
            ) {
                std::cerr << "Unsupported framebuffer pixel format\n";
                close();
                return false;
            }

            bytesPerPixel_ =
                screenInfo_.bits_per_pixel / 8;

            const std::size_t pixelsPerLine =
                fixedInfo_.line_length / bytesPerPixel_;

            const std::size_t visibleYEnd =
                static_cast<std::size_t>(screenInfo_.yoffset) +
                screenInfo_.yres;

            if (
                screenInfo_.xres == 0 ||
                screenInfo_.yres == 0 ||
                fixedInfo_.line_length == 0 ||
                fixedInfo_.smem_len == 0 ||
                screenInfo_.xoffset > pixelsPerLine ||
                screenInfo_.xres > pixelsPerLine - screenInfo_.xoffset ||
                visibleYEnd > fixedInfo_.smem_len / fixedInfo_.line_length
            ) {
                std::cerr << "Invalid framebuffer dimensions or memory size\n";
                close();
                return false;
            }

            const auto validField =
                [bits = screenInfo_.bits_per_pixel](
                    const fb_bitfield& field
                ) {
                    return
                        field.length <= bits &&
                        field.offset <= bits - field.length;
                };

            if (
                !validField(screenInfo_.red) ||
                !validField(screenInfo_.green) ||
                !validField(screenInfo_.blue) ||
                !validField(screenInfo_.transp)
            ) {
                std::cerr << "Framebuffer has invalid color channel information\n";
                close();
                return false;
            }

            buildLUTs();

            mappingSize_ = fixedInfo_.smem_len;

            framebuffer_ = mmap(
                nullptr,
                mappingSize_,
                PROT_READ | PROT_WRITE,
                MAP_SHARED,
                fd_,
                0
            );

            if (framebuffer_ == MAP_FAILED) {
                framebuffer_ = nullptr;
                std::perror("Could not map framebuffer memory");
                close();
                return false;
            }

            width_ = screenInfo_.xres;
            height_ = screenInfo_.yres;

            return true;
        }

        // ====================================================
        // CLEAR
        // ====================================================

        bool clear(uint32_t color) {
            if (!framebuffer_ || bytesPerPixel_ == 0)
                return false;

            const uint32_t pixel = packColor(color);

            const size_t bytes = bytesPerPixel_;

            for (unsigned int y = 0; y < height_; ++y) {
                for (unsigned int x = 0; x < width_; ++x) {
                    const size_t offset =
                        static_cast<size_t>(y) * fixedInfo_.line_length +
                        static_cast<size_t>(x) * bytes;

                    if (offset + bytes > mappingSize_)
                        return false;

                    std::memcpy(
                        static_cast<uint8_t*>(framebuffer_) + offset,
                        &pixel,
                        bytes
                    );
                }
            }

            return true;
        }

        // ====================================================
        // CLOSE
        // ====================================================

        void close() {

            if (framebuffer_ != nullptr) {
                munmap(framebuffer_, mappingSize_);
                framebuffer_ = nullptr;
            }

            if (fd_ != -1) {
                ::close(fd_);
                fd_ = -1;
            }

            mappingSize_ = 0;
            bytesPerPixel_ = 0;

            width_ = 0;
            height_ = 0;
            hasLastColor_ = false;
        }


        // ====================================================
        // INFORMATION
        // ====================================================

        unsigned int width() const {
            return width_;
        }

        unsigned int height() const {
            return height_;
        }

        unsigned int bitsPerPixel() const {
            return screenInfo_.bits_per_pixel;
        }


        // ====================================================
        // SET PIXEL
        // ====================================================

        bool setPixel(
            unsigned int x,
            unsigned int y,
            uint32_t color
        ) {

            if (
                !framebuffer_ ||
                x >= width_ ||
                y >= height_ ||
                bytesPerPixel_ == 0 ||
                bytesPerPixel_ > sizeof(color)
            ) {
                return false;
            }

            auto* pixels =
                static_cast<uint8_t*>(framebuffer_);

            const std::size_t offset =
                (static_cast<std::size_t>(y) + screenInfo_.yoffset)
                    * fixedInfo_.line_length +
                (static_cast<std::size_t>(x) + screenInfo_.xoffset)
                    * bytesPerPixel_;

            const uint32_t pixel = packColor(color);

            std::memcpy(
                pixels + offset,
                &pixel,
                bytesPerPixel_
            );

            return true;
        }


        // ====================================================
        // GET PIXEL
        // ====================================================

        bool getPixel(
            unsigned int x,
            unsigned int y,
            uint32_t& color
        ) {

            if (
                !framebuffer_ ||
                x >= width_ ||
                y >= height_ ||
                bytesPerPixel_ == 0 ||
                bytesPerPixel_ > sizeof(uint32_t)
            ) {
                return false;
            }

            const auto* pixels =
                static_cast<const uint8_t*>(framebuffer_);

            const std::size_t offset =
                (static_cast<std::size_t>(y) + screenInfo_.yoffset)
                    * fixedInfo_.line_length +
                (static_cast<std::size_t>(x) + screenInfo_.xoffset)
                    * bytesPerPixel_;

            if (
                offset > mappingSize_ ||
                bytesPerPixel_ > mappingSize_ - offset
            ) {
                return false;
            }

            uint64_t pixel = 0;

            std::memcpy(
                &pixel,
                pixels + offset,
                bytesPerPixel_
            );

            const uint8_t r = toChannel(
                screenInfo_.red, pixel, redTo8_
            );
            const uint8_t g = toChannel(
                screenInfo_.green, pixel, greenTo8_
            );
            const uint8_t b = toChannel(
                screenInfo_.blue, pixel, blueTo8_
            );

            color =
                (uint32_t{255} << 24) |
                (static_cast<uint32_t>(r) << 16) |
                (static_cast<uint32_t>(g) << 8) |
                static_cast<uint32_t>(b);

            return true;
        }


        // ====================================================
        // DESTRUCTOR
        // ====================================================

        ~FrameBuffer() {
            close();
        }
    };

    FrameBuffer frameBuffer;
};


// ============================================================
// SCREEN IMPLEMENTATION
// ============================================================

inline Screen_::Screen_() = default;

inline Screen_::~Screen_() = default;


inline bool Screen_::init() {

    if (initialized)
        return true;

    initializer_ = std::make_unique<Init>(*this);

    return initialized;
}


// ============================================================
// SCREEN SET PIXEL
// ============================================================

inline bool Screen_::setPixel(
    unsigned int _x,
    unsigned int _y,
    uint32_t _color
) {

    if (!initialized || !initializer_)
        return false;

    return initializer_->setPixel(
        _x,
        _y,
        _color
    );
}


// ============================================================
// SCREEN GET PIXEL
// ============================================================

inline bool Screen_::getPixel(
    unsigned int _x,
    unsigned int _y,
    uint32_t& _color
) {

    if (!initialized || !initializer_)
        return false;

    return initializer_->getPixel(
        _x,
        _y,
        _color
    );
}

inline bool Screen_::clear(uint32_t color) {
    if (!initialized || !initializer_)
        return false;

    return initializer_->clear(color);
}

} // namespace _Screen

#endif // PIXEL_IO_SCREEN_HPP
