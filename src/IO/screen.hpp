
#ifndef PIXEL_IO_SCREEN_HPP
#define PIXEL_IO_SCREEN_HPP

// include
#include "../../include/help.hpp"
#include "../render_scale.hpp"
#include "control.hpp"

#include <vector>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <iostream>
#include <algorithm>
#include <utility>

namespace _Screen {

class Init;

inline std::uint32_t opaqueScreenColor(std::uint32_t color) {
    return (color >> 24) == 0 ? (color | 0xFF000000u) : color;
}

struct Screen_ {
    // Internal render resolution. At renderScale 1 this is the framebuffer
    // size; with supersampling it is output * scale.
    struct Geometry {
        unsigned int width = 0;
        unsigned int height = 0;
        unsigned int bitsPerPixel = 0;
        unsigned int outputWidth = 0;
        unsigned int outputHeight = 0;
        Dezimal renderScale = 1;
    } geometry;

    struct Framebuffer {
        std::uint32_t bgColor = 0xFF000000u;
        std::vector<std::uint32_t> pixels;
        bool dirty = true;
    } framebuffer;

    struct State {
        bool initialized = false;
        bool isDISPLAY_TTY = true;
        unsigned long long frames = 0;
    } state;

    struct Identity {
        std::string controlId;
    } identity;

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

    // Supersampling: draw into a larger CPU buffer and present it downsampled
    // onto the real framebuffer. Default 1 keeps the old direct-write path.
    bool setRenderScale(const Dezimal& value);
    const Dezimal& renderScale() const { return geometry.renderScale; }

    unsigned int outputWidth() const { return geometry.outputWidth; }
    unsigned int outputHeight() const { return geometry.outputHeight; }

    bool usesInternalBuffer() const {
        return geometry.renderScale.toDouble() != 1.0;
    }

    void invalidate() { framebuffer.dirty = true; }
    void setBgColor(uint32_t color) {
        framebuffer.bgColor = opaqueScreenColor(color);
        invalidate();
    }

    // Re-rasterises only when the internal buffer changed. At scale 1 the
    // framebuffer was already written directly, so this is a no-op.
    bool present();

    std::vector<std::uint32_t> resolveToOutput() const;
    bool getOutputPixel(
        unsigned int x, unsigned int y, std::uint32_t& color
    ) const;

    // Structured API: grouped entry points for the screen object. Definitions
    // are in structured_api.hpp; data is grouped in geometry/framebuffer/state.
    struct Lifecycle {
        static bool init(Screen_& screen);
    };

    struct View {
        static bool setRenderScale(Screen_& screen, const Dezimal& scale);
        static Dezimal renderScale(const Screen_& screen);
        static unsigned int outputWidth(const Screen_& screen);
        static unsigned int outputHeight(const Screen_& screen);
        static std::pair<unsigned int, unsigned int> outputSize(
            const Screen_& screen
        );
        static bool usesInternalBuffer(const Screen_& screen);
        static bool present(Screen_& screen);
    };

    struct Pixels {
        static bool set(
            Screen_& screen, unsigned int x, unsigned int y, uint32_t color
        );
        static bool get(
            Screen_& screen, unsigned int x, unsigned int y, uint32_t& color
        );
        static bool clear(Screen_& screen, uint32_t color);
        static bool outputPixel(
            const Screen_& screen,
            unsigned int x, unsigned int y, uint32_t& color
        );
    };

private:
    friend class Init;

    struct Device {
        std::unique_ptr<Init> initializer;
    } device;
};


class Init {
public:

    explicit Init(Screen_& screen) : screen_(screen) {
        screen_.state.initialized = false;

        if (!frameBuffer.init())
            return;

        screen_.geometry.outputWidth = frameBuffer.width();
        screen_.geometry.outputHeight = frameBuffer.height();
        screen_.geometry.bitsPerPixel = frameBuffer.bitsPerPixel();

        if (!applyScale(screen_.geometry.renderScale))
            return;

        screen_.state.initialized = true;
    }

    bool applyScale(const Dezimal& value) {
        if (frameBuffer.width() == 0 || frameBuffer.height() == 0)
            return false;

        screen_.geometry.outputWidth = frameBuffer.width();
        screen_.geometry.outputHeight = frameBuffer.height();

        const int internalWidth = Pixel::Detail::scaledDimension(
            static_cast<int>(screen_.geometry.outputWidth), value
        );
        const int internalHeight = Pixel::Detail::scaledDimension(
            static_cast<int>(screen_.geometry.outputHeight), value
        );

        if (internalWidth <= 0 || internalHeight <= 0)
            return false;

        screen_.geometry.width = static_cast<unsigned int>(internalWidth);
        screen_.geometry.height = static_cast<unsigned int>(internalHeight);

        if (screen_.usesInternalBuffer()) {
            screen_.framebuffer.pixels.assign(
                static_cast<std::size_t>(screen_.geometry.width) * screen_.geometry.height,
                screen_.framebuffer.bgColor
            );
            screen_.framebuffer.dirty = true;
        } else {
            screen_.framebuffer.pixels.clear();
            screen_.framebuffer.dirty = false;
            frameBuffer.clear(screen_.framebuffer.bgColor);
        }

        return true;
    }

    bool setRenderScale(const Dezimal& value) {
        if (!Pixel::Detail::validRenderScale(value))
            return false;

        if (value == screen_.geometry.renderScale)
            return true;

        // Keep the last frame visible before switching resolutions.
        if (screen_.usesInternalBuffer() && !present())
            return false;

        screen_.geometry.renderScale = Pixel::Detail::clampRenderScale(value);
        return applyScale(screen_.geometry.renderScale);
    }

    bool setPixel(
        unsigned int x,
        unsigned int y,
        std::uint32_t color
    ) {
        if (!screen_.usesInternalBuffer())
            return frameBuffer.setPixel(x, y, color);

        if (x >= screen_.geometry.width || y >= screen_.geometry.height)
            return true;

        screen_.framebuffer.pixels[
            static_cast<std::size_t>(y) * screen_.geometry.width + x
        ] = opaqueScreenColor(color);
        screen_.framebuffer.dirty = true;
        return true;
    }

    bool clear(std::uint32_t color) {
        if (!screen_.usesInternalBuffer())
            return frameBuffer.clear(color);

        screen_.framebuffer.bgColor = opaqueScreenColor(color);
        std::fill(screen_.framebuffer.pixels.begin(), screen_.framebuffer.pixels.end(),
                  screen_.framebuffer.bgColor);
        screen_.framebuffer.dirty = true;
        return true;
    }

    bool getPixel(
        unsigned int x,
        unsigned int y,
        std::uint32_t& color
    ) {
        if (!screen_.usesInternalBuffer())
            return frameBuffer.getPixel(x, y, color);

        if (x >= screen_.geometry.width || y >= screen_.geometry.height)
            return false;

        color = screen_.framebuffer.pixels[
            static_cast<std::size_t>(y) * screen_.geometry.width + x
        ];
        return true;
    }

    bool present() {
        if (!screen_.state.initialized || !screen_.usesInternalBuffer())
            return true;

        if (!screen_.framebuffer.dirty)
            return true;

        const double scale = screen_.geometry.renderScale.toDouble();

        for (unsigned int y = 0; y < screen_.geometry.outputHeight; ++y) {
            for (unsigned int x = 0; x < screen_.geometry.outputWidth; ++x) {
                const std::uint32_t color =
                    Pixel::Detail::downsamplePixel(
                        screen_.framebuffer.pixels.data(),
                        screen_.geometry.width,
                        screen_.geometry.height,
                        x, y, scale
                    );

                if (!frameBuffer.setPixel(x, y, color))
                    return false;
            }
        }

        screen_.framebuffer.dirty = false;
        ++screen_.state.frames;
        return true;
    }

private:

    Screen_& screen_;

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
        std::array<std::uint8_t, 256> alphaTo8_{};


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
            reverse(screenInfo_.transp, alphaTo8_);
        }

        // No cache: one FrameBuffer instance may be shared by several
        // threads, and an unsynchronized "last color" slot is a data race.
        std::uint32_t packColor(std::uint32_t color) const {
            return
                redLUT_[(color >> 16) & 0xFFu] |
                greenLUT_[(color >> 8) & 0xFFu] |
                blueLUT_[color & 0xFFu] |
                alphaLUT_[(color >> 24) & 0xFFu];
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

            // Linux reports bit offsets relative to the least significant
            // bit of the pixel value; shift the value into place before
            // scaling the channel to 8 bits.
            const std::uint64_t channel =
                (value >> field.offset) & maximum;

            if (field.length <= 8)
                return table[channel & 0xFFu];

            return static_cast<std::uint8_t>(
                (channel * 255 + maximum / 2) / maximum
            );
        }

        // Linux framebuffer bitfields are offsets within the pixel value.
        // Write/read the value byte by byte (least significant byte first)
        // instead of memcpy-ing a host-endian uint32 into video memory.
        static void storePixel(
            std::uint8_t* destination,
            std::uint32_t packed,
            std::size_t bytes
        ) {
            for (std::size_t i = 0; i < bytes; ++i)
                destination[i] =
                    static_cast<std::uint8_t>(packed >> (i * 8));
        }

        static std::uint64_t loadPixel(
            const std::uint8_t* source,
            std::size_t bytes
        ) {
            std::uint64_t value = 0;

            for (std::size_t i = 0; i < bytes; ++i)
                value |= static_cast<std::uint64_t>(source[i]) << (i * 8);

            return value;
        }

        bool pixelOffset(
            unsigned int x,
            unsigned int y,
            std::size_t& offset
        ) const {
            if (
                !framebuffer_ ||
                x >= width_ ||
                y >= height_ ||
                bytesPerPixel_ == 0 ||
                fixedInfo_.line_length == 0
            ) {
                return false;
            }

            const std::uint64_t row =
                static_cast<std::uint64_t>(y) + screenInfo_.yoffset;
            const std::uint64_t column =
                static_cast<std::uint64_t>(x) + screenInfo_.xoffset;
            const std::uint64_t line =
                fixedInfo_.line_length;
            const std::uint64_t bytes =
                bytesPerPixel_;
            const std::uint64_t maximum =
                std::numeric_limits<std::size_t>::max();

            if (row > maximum / line)
                return false;

            const std::uint64_t rowBytes = row * line;

            if (column > (maximum - rowBytes) / bytes)
                return false;

            const std::uint64_t result = rowBytes + column * bytes;

            if (
                result > mappingSize_ ||
                bytes > mappingSize_ - result
            ) {
                return false;
            }

            offset = static_cast<std::size_t>(result);
            return true;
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
            auto* pixels = static_cast<uint8_t*>(framebuffer_);

            for (unsigned int y = 0; y < height_; ++y) {
                for (unsigned int x = 0; x < width_; ++x) {
                    std::size_t offset = 0;

                    // Honour the same virtual offsets as setPixel()/getPixel()
                    // and verify every write stays inside the mapping.
                    if (!pixelOffset(x, y, offset))
                        return false;

                    storePixel(
                        pixels + offset,
                        pixel,
                        bytesPerPixel_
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

            std::size_t offset = 0;

            if (
                bytesPerPixel_ > sizeof(color) ||
                !pixelOffset(x, y, offset)
            ) {
                return false;
            }

            storePixel(
                static_cast<uint8_t*>(framebuffer_) + offset,
                packColor(color),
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

            std::size_t offset = 0;

            if (
                bytesPerPixel_ > sizeof(uint32_t) ||
                !pixelOffset(x, y, offset)
            ) {
                return false;
            }

            const std::uint64_t pixel = loadPixel(
                static_cast<const uint8_t*>(framebuffer_) + offset,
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

            // Decode the framebuffer transparency channel instead of
            // inventing 255. Legacy RGB_* colors have alpha 0 = opaque, so
            // a decoded alpha of 0 is promoted back to 255.
            uint8_t a = toChannel(
                screenInfo_.transp, pixel, alphaTo8_
            );

            if (a == 0)
                a = 255;

            color =
                (static_cast<uint32_t>(a) << 24) |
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

inline Screen_::Screen_() {
    identity.controlId = Pixel::Control::registry().add("screen");

    Pixel::Control::registry().expose(
        identity.controlId, "width", [this] { return std::to_string(geometry.width); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "height", [this] { return std::to_string(geometry.height); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "outputWidth",
        [this] { return std::to_string(geometry.outputWidth); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "outputHeight",
        [this] { return std::to_string(geometry.outputHeight); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "renderScale",
        [this] { return geometry.renderScale.toString(); },
        [this](const std::string& value) {
            return setRenderScale(Dezimal(value));
        }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "dirty", [this] { return std::to_string(framebuffer.dirty); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "bitsPerPixel",
        [this] { return std::to_string(geometry.bitsPerPixel); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "initialized",
        [this] { return std::to_string(state.initialized); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "isDISPLAY_TTY",
        [this] { return std::to_string(state.isDISPLAY_TTY); }
    );
    Pixel::Control::registry().expose(
        identity.controlId, "frames",
        [this] { return std::to_string(state.frames); }
    );

    Pixel::Control::registry().action(
        identity.controlId, "init",
        [this](const std::vector<std::string>&) {
            return std::string(init() ? "initialized" : "error: init failed");
        }
    );

    Pixel::Control::registry().log(identity.controlId + " created");
}

inline Screen_::~Screen_() {
    Pixel::Control::registry().log(identity.controlId + " destroyed");
    Pixel::Control::registry().remove(identity.controlId);
}


inline bool Screen_::init() {

    if (state.initialized)
        return true;

    device.initializer = std::make_unique<Init>(*this);

    if (state.initialized) {
        Pixel::Control::registry().log(
            identity.controlId + " initialized " + std::to_string(geometry.width) + "x" +
            std::to_string(geometry.height)
        );
    } else {
        Pixel::Control::registry().log(
            identity.controlId + " init failed: no usable framebuffer"
        );
    }

    return state.initialized;
}


// ============================================================
// SCREEN SET PIXEL
// ============================================================

inline bool Screen_::setPixel(
    unsigned int _x,
    unsigned int _y,
    uint32_t _color
) {

    if (!state.initialized || !device.initializer)
        return false;

    return device.initializer->setPixel(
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

    if (!state.initialized || !device.initializer)
        return false;

    return device.initializer->getPixel(
        _x,
        _y,
        _color
    );
}

inline bool Screen_::clear(uint32_t color) {
    if (!state.initialized || !device.initializer)
        return false;

    const bool result = device.initializer->clear(color);

    // The direct path is already visible. Supersampled frames are counted by
    // present(), which is the only place that touches the real framebuffer.
    if (result && !usesInternalBuffer())
        ++state.frames;

    return result;
}


// ============================================================
// SCREEN SUPERSAMPLING
// ============================================================

inline bool Screen_::setRenderScale(const Dezimal& value) {
    if (!Pixel::Detail::validRenderScale(value))
        return false;

    if (!device.initializer) {
        geometry.renderScale = Pixel::Detail::clampRenderScale(value);
        return true;
    }

    return device.initializer->setRenderScale(value);
}

inline bool Screen_::present() {
    if (!state.initialized || !device.initializer)
        return false;

    return device.initializer->present();
}

inline std::vector<std::uint32_t> Screen_::resolveToOutput() const {
    const std::size_t count =
        static_cast<std::size_t>(geometry.outputWidth) * geometry.outputHeight;

    std::vector<std::uint32_t> result(count, opaqueScreenColor(framebuffer.bgColor));

    if (!state.initialized || geometry.outputWidth == 0 || geometry.outputHeight == 0)
        return result;

    if (usesInternalBuffer()) {
        const double scale = geometry.renderScale.toDouble();

        for (unsigned int y = 0; y < geometry.outputHeight; ++y) {
            for (unsigned int x = 0; x < geometry.outputWidth; ++x) {
                result[
                    static_cast<std::size_t>(y) * geometry.outputWidth + x
                ] = Pixel::Detail::downsamplePixel(
                    framebuffer.pixels.data(), geometry.width, geometry.height, x, y, scale
                );
            }
        }

        return result;
    }

    for (unsigned int y = 0; y < geometry.outputHeight; ++y) {
        for (unsigned int x = 0; x < geometry.outputWidth; ++x) {
            std::uint32_t color = 0;
            if (device.initializer->getPixel(x, y, color))
                result[static_cast<std::size_t>(y) * geometry.outputWidth + x] = color;
        }
    }

    return result;
}

inline bool Screen_::getOutputPixel(
    unsigned int x, unsigned int y, std::uint32_t& color
) const {
    if (x >= geometry.outputWidth || y >= geometry.outputHeight)
        return false;

    if (!state.initialized || !device.initializer)
        return false;

    if (!usesInternalBuffer())
        return device.initializer->getPixel(x, y, color);

    color = Pixel::Detail::downsamplePixel(
        framebuffer.pixels.data(), geometry.width, geometry.height, x, y, geometry.renderScale.toDouble()
    );
    return true;
}

} // namespace _Screen

#endif // PIXEL_IO_SCREEN_HPP
