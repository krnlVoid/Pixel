
#ifndef PIXEL_IO_SCREEN_HPP
#define PIXEL_IO_SCREEN_HPP

// include
#include "../../include/help.hpp"

#include <vector>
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


        // ====================================================
        // INITIALIZE
        // ====================================================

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

            const uint32_t r = (color >> 16) & 0xFF;
            const uint32_t g = (color >> 8) & 0xFF;
            const uint32_t b = color & 0xFF;
            const uint32_t a = (color >> 24) & 0xFF;

            uint32_t pixel = 0;

            auto setChannel = [&](const fb_bitfield& field, uint32_t value) {
                if (field.length == 0)
                    return;

                const uint64_t mask =
                    (uint64_t{1} << field.length) - 1;

                pixel |= static_cast<uint32_t>(
                    ((static_cast<uint64_t>(value) * mask + 127) / 255)
                    << field.offset
                );
            };

            setChannel(screenInfo_.red, r);
            setChannel(screenInfo_.green, g);
            setChannel(screenInfo_.blue, b);
            setChannel(screenInfo_.transp, a);

            if (screenInfo_.transp.length == 0) {
                // Kein Alpha-Kanal vorhanden.
            }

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

            const uint8_t channels[4] = {
                static_cast<uint8_t>((color >> 16) & 0xFF),
                static_cast<uint8_t>((color >> 8) & 0xFF),
                static_cast<uint8_t>(color & 0xFF),
                static_cast<uint8_t>((color >> 24) & 0xFF)
            };

            const fb_bitfield* fields[4] = {
                &screenInfo_.red,
                &screenInfo_.green,
                &screenInfo_.blue,
                &screenInfo_.transp
            };

            uint64_t pixel = 0;

            for (std::size_t i = 0; i < 4; ++i) {

                const unsigned int length =
                    fields[i]->length;

                if (length == 0)
                    continue;

                const uint64_t maximum =
                    (uint64_t{1} << length) - 1;

                const uint8_t channel =
                    i == 3 && channels[i] == 0
                        ? 0xFF
                        : channels[i];

                const uint64_t value =
                    (static_cast<uint64_t>(channel) * maximum + 127) / 255;

                pixel |= value << fields[i]->offset;
            }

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

            const fb_bitfield* fields[3] = {
                &screenInfo_.red,
                &screenInfo_.green,
                &screenInfo_.blue
            };

            uint8_t channels[3] = {};

            for (std::size_t i = 0; i < 3; ++i) {

                const unsigned int length =
                    fields[i]->length;

                if (length == 0)
                    continue;

                const uint64_t maximum =
                    (uint64_t{1} << length) - 1;

                const uint64_t value =
                    (pixel >> fields[i]->offset) & maximum;

                channels[i] = static_cast<uint8_t>(
                    (value * 255 + maximum / 2) / maximum
                );
            }

            color =
                (uint32_t{255} << 24) |
                (static_cast<uint32_t>(channels[0]) << 16) |
                (static_cast<uint32_t>(channels[1]) << 8) |
                static_cast<uint32_t>(channels[2]);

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
